#include "backend.h"

#include <esp_heap_caps.h>

#include <new>

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include <atomic>
#include <ctime>

#include "app/images.h"
#include "retry_policy.h"
#include "spotify/api.h"
#include "spotify/auth.h"
#include "sys/https.h"
#include "sys/portal.h"
#include "sys/wifi_mgr.h"
#include "timing_policy.h"

void event_free(Event& e) {
  switch (e.type) {
    case EvtType::Playback: delete static_cast<sp::Playback*>(e.payload); break;
    case EvtType::PageLoaded: delete static_cast<PageEvt*>(e.payload); break;
    case EvtType::DetailLoaded: delete static_cast<DetailEvt*>(e.payload); break;
    case EvtType::SearchLoaded: delete static_cast<SearchEvt*>(e.payload); break;
    case EvtType::Devices: delete static_cast<DevicesEvt*>(e.payload); break;
    case EvtType::Error:
    case EvtType::PortalInfo:
    case EvtType::WifiResult: delete static_cast<std::string*>(e.payload); break;
    case EvtType::WifiScanDone: delete static_cast<std::vector<WifiNetwork>*>(e.payload); break;
    default: break;
  }
  e.payload = nullptr;
}

namespace {
constexpr uint32_t kTaskStack = 10 * 1024;  // measured peak ~6.2 KB (TLS handshake)
constexpr uint32_t kAfterCommandPollMs = 500;

QueueHandle_t cmd_q = nullptr;
QueueHandle_t evt_q = nullptr;
TaskHandle_t net_task = nullptr;
std::atomic<uint16_t> request_ids{1};

Https https;
Api api(https);

// Backend state (network task only).
sp::Playback last;
bool liked = false;
bool online = false;
bool logged_in = false;
bool login_done = false;  // set by the portal handler, acted on in the loop
uint32_t last_activity = 0;
uint32_t next_poll_at = 0;
uint32_t paused_until = 0;  // rate-limit / quota back-off
std::string last_cover_url;
bool offline_announced = false;

void emit(EvtType type, int32_t a = 0, void* payload = nullptr) {
  Event e{type, a, payload};
  if (xQueueSend(evt_q, &e, 0) != pdTRUE) {
    Serial.println("[backend] event queue full, dropping");
    event_free(e);
  }
}

void emit_toast(const std::string& text) {
  if (!text.empty()) emit(EvtType::Error, 0, new std::string(text));
}

void emit_playback(int32_t optimistic = 0) { emit(EvtType::Playback, optimistic, new sp::Playback(last)); }

uint32_t now_ms() { return millis(); }

void start_login(bool relogin);

// Shared error handling: toast, back-off, re-login. Returns r.ok().
bool handle(const ApiResult& r) {
  if (r.ok()) return true;
  if (r.kind == sp::ErrorKind::NeedsRelogin) {
    if (!portal_active()) {
      auth_logout();  // the stored refresh token is dead: forget it so a reboot also asks to log in
      start_login(true);
    }
    return false;
  }
  if (r.kind == sp::ErrorKind::RateLimited || r.kind == sp::ErrorKind::QuotaExceeded) {
    paused_until = now_ms() + (r.delayMs ? r.delayMs : 5000);
  }
  if (r.kind == sp::ErrorKind::Network) {
    // Transient: the next poll retries.
    return false;
  }
  emit_toast(sp::errorToast(r.kind, r.delayMs));
  return false;
}

void schedule_poll(uint32_t inMs) {
  uint32_t t = now_ms() + inMs;
  if (next_poll_at == 0 || int32_t(t - next_poll_at) < 0) next_poll_at = t;  // wrap-safe "earlier"
}

// Loads the cover, or a placeholder when there is none / the decode fails. Failed URLs are
// remembered so a progressive JPEG is not downloaded again on every poll.
void load_cover(const std::string& url) {
  last_cover_url = url;
  if (url.empty() || !images_load_cover(url.c_str())) images_cover_placeholder();
  emit(EvtType::Cover, 0);
}

void poll() {
  sp::Playback pb;
  ApiResult r = api.getPlayback(pb);
  bool playing = last.hasItem && last.isPlaying;
  sp::ScreenPower power = sp::screenPowerFor(now_ms() - last_activity, playing);
  next_poll_at = now_ms() + sp::pollIntervalMs(power, playing);
  if (!handle(r)) return;
  bool itemChanged = pb.itemUri != last.itemUri;
  last = pb;
  emit_playback();
  if (!pb.hasItem) return;
  if (itemChanged || pb.coverUrl300 != last_cover_url) load_cover(pb.coverUrl300);
  if (itemChanged && pb.type == sp::ItemType::Track) {
    bool l = false;
    if (api.isLiked(pb.itemUri, l).ok()) {
      liked = l;
      emit(EvtType::Liked, liked ? 1 : 0);
    }
  }
}

std::string pending_code, pending_verifier;  // set by the portal, exchanged in the task loop

void on_auth_code(const std::string& code, const std::string& verifier) {
  pending_code = code;
  pending_verifier = verifier;
}

void exchange_pending_code() {
  // The web server and mDNS hold enough heap that the TLS certificate check can fail to
  // allocate (reported as "certificate verification failed"): stop them for the exchange.
  delay(300);  // let the "正在完成登入" page finish sending
  portal_stop();
  https.close();
  Serial.printf("[auth] exchanging code, heap free=%u largest=%u\n", (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT),
                (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
  sp::TokenApply r = auth_exchange(https, pending_code, pending_verifier);
  pending_code.clear();
  pending_verifier.clear();
  if (r == sp::TokenApply::Ok) {
    login_done = true;
    return;
  }
  portal_start(on_auth_code);
  portal_set_status(r == sp::TokenApply::NeedsRelogin ? "Spotify 拒絕了這次登入，請重新按「登入 Spotify」。"
                                                      : "連不上 Spotify，請重新按「登入 Spotify」再試一次。",
                    true);
}

void start_login(bool relogin) {
  logged_in = false;
  portal_start(on_auth_code);
  emit(EvtType::NeedsLogin, relogin ? 1 : 0);
  emit(EvtType::PortalInfo, 0, new std::string(portal_ip_url()));
}

void after_control() {
  emit_playback(1);  // optimistic state (the UI keeps its own progress clock)
  schedule_poll(kAfterCommandPollMs);
}

void load_page(const Command& c) {
  auto* ev = new PageEvt{uint16_t(c.b), sp::PageKind(c.a), {}};
  ApiResult r;
  const std::string id = c.s1;
  switch (ev->kind) {
    case sp::PageKind::MyPlaylists: r = api.myPlaylists(c.c, ev->page); break;
    case sp::PageKind::SavedTracks: r = api.savedTracks(c.c, ev->page); break;
    case sp::PageKind::RecentlyPlayed: r = api.recentlyPlayed(ev->page); break;
    case sp::PageKind::PlaylistItems: r = api.playlistItems(id, c.c, ev->page); break;
    case sp::PageKind::AlbumTracks: r = api.albumTracks(id, c.c, ev->page); break;
    case sp::PageKind::ArtistAlbums: r = api.artistAlbums(id, c.c, ev->page); break;
    default: break;
  }
  if (!handle(r) && r.kind != sp::ErrorKind::NotFound && r.kind != sp::ErrorKind::Forbidden) ev->failed = true;
  emit(EvtType::PageLoaded, 0, ev);
}

void load_detail(const Command& c) {
  auto* ev = new DetailEvt{uint16_t(c.b), {}, {}};
  const std::string id = c.s1;
  const auto type = sp::ItemType(c.a);
  ApiResult r;
  if (type == sp::ItemType::Playlist) {
    r = api.playlist(id, ev->header);
    if (r.ok()) {
      ApiResult items = api.playlistItems(id, 0, ev->firstPage);
      if (items.kind == sp::ErrorKind::NotFound || items.kind == sp::ErrorKind::Forbidden)
        ev->header.itemsReadable = false;  // e.g. Spotify editorial playlists
      else handle(items);
    }
  } else if (type == sp::ItemType::Album) {
    r = api.album(id, ev->header);
    if (r.ok()) handle(api.albumTracks(id, 0, ev->firstPage));
  } else if (type == sp::ItemType::Artist) {
    r = api.artist(id, ev->header);
    if (r.ok()) handle(api.artistAlbums(id, 0, ev->firstPage));
  }
  if (!handle(r)) ev->failed = true;
  emit(EvtType::DetailLoaded, 0, ev);
}

// A request ran the heap dry (the ESP32 has no PSRAM): drop the TLS connection, which holds
// most of the heap, and carry on; the next request reconnects.
void out_of_memory() {
  https.close();
  Serial.printf("[backend] out of memory, heap now %u\n", (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT));
  try {
    emit_toast("記憶體不足，請再試一次");
  } catch (const std::bad_alloc&) {
  }
}

// Answers a load command that cannot run (offline / logged out / out of memory) with a failed result.
void fail_load(const Command& c) {
  switch (c.type) {
    case CmdType::LoadLibrary:
    case CmdType::LoadMore:
    case CmdType::SearchMore: {
      auto* ev = new PageEvt{uint16_t(c.b), sp::PageKind(c.a), {}};
      ev->failed = true;
      emit(EvtType::PageLoaded, 0, ev);
      break;
    }
    case CmdType::LoadDetail: {
      auto* ev = new DetailEvt{uint16_t(c.b), {}, {}};
      ev->failed = true;
      emit(EvtType::DetailLoaded, 0, ev);
      break;
    }
    case CmdType::Search: {
      auto* ev = new SearchEvt{uint16_t(c.b), c.s2, {}};
      ev->failed = true;
      emit(EvtType::SearchLoaded, 0, ev);
      break;
    }
    case CmdType::LoadDevices: {
      auto* ev = new DevicesEvt{uint16_t(c.b), {}};
      ev->failed = true;
      emit(EvtType::Devices, 0, ev);
      break;
    }
    default: break;
  }
}

void run(const Command& c) {
  ApiResult r;
  switch (c.type) {
    case CmdType::Activity: {
      bool wasIdle = sp::screenPowerFor(now_ms() - last_activity, last.isPlaying) != sp::ScreenPower::On;
      last_activity = now_ms();
      if (wasIdle) schedule_poll(0);
      return;
    }
    case CmdType::StartLogin: start_login(false); return;
    case CmdType::Logout:
      auth_logout();
      start_login(false);
      return;
    case CmdType::WifiScan: emit(EvtType::WifiScanDone, 0, new std::vector<WifiNetwork>(wifi_scan())); return;
    case CmdType::WifiConnect: {
      std::string err;
      bool ok = wifi_connect(c.s1, c.s2, 20000, &err);
      emit(EvtType::WifiResult, ok ? 1 : 0, ok ? nullptr : new std::string(err));
      return;
    }
    case CmdType::WifiForget: wifi_forget(); return;
#ifdef DEV_SHELL
    case CmdType::DevTls: {
      time_t t = time(nullptr);
      Serial.printf("[tls] time=%lld (%s) heap free=%u largest=%u\n", (long long)t, ctime(&t),
                    (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
      for (const char* host : {"accounts.spotify.com", "api.spotify.com", "i.scdn.co"}) {
        https.close();
        bool ok = https.begin(host);
        Serial.printf("[tls] %s -> %s\n", host, ok ? "OK" : "FAILED");
      }
      https.close();
      return;
    }
#endif
    default: break;
  }
  if (!logged_in || !online) {
    fail_load(c);  // screens waiting for this would otherwise show 載入中… forever
    return;
  }
#ifdef DEV_SHELL
  if (c.type != CmdType::LoadThumb) Serial.printf("[cmd] %d a=%ld s1=%s\n", int(c.type), (long)c.a, c.s1);
#endif

  switch (c.type) {
    case CmdType::PlayPause:
      r = last.isPlaying ? api.pause() : api.play();
      if (handle(r)) last.isPlaying = !last.isPlaying;
      after_control();
      break;
    case CmdType::Next: handle(api.next()); after_control(); break;
    case CmdType::Prev: handle(api.previous()); after_control(); break;
    case CmdType::Seek:
      if (handle(api.seek(uint32_t(c.a)))) last.progressMs = uint32_t(c.a);
      after_control();
      break;
    case CmdType::SetVolume:
      if (handle(api.setVolume(uint8_t(c.a)))) last.device.volumePercent = int8_t(c.a);
      break;
    case CmdType::ToggleShuffle:
      if (handle(api.setShuffle(c.a != 0))) last.shuffle = c.a != 0;
      after_control();
      break;
    case CmdType::CycleRepeat: {
      sp::RepeatMode next = sp::nextRepeat(last.repeat);
      if (handle(api.setRepeat(next))) last.repeat = next;
      after_control();
      break;
    }
    case CmdType::ToggleLike:
      if (last.hasItem && last.type == sp::ItemType::Track && handle(api.setLiked(last.itemUri, !liked))) {
        liked = !liked;
        emit(EvtType::Liked, liked ? 1 : 0);
      }
      break;
    case CmdType::PlayContext: handle(api.playContext(c.s1, c.s2)); after_control(); break;
    case CmdType::PlayUris:
      if (c.uris) handle(api.playUris(*c.uris));
      after_control();
      break;
    case CmdType::Queue:
      if (handle(api.queue(c.s1))) emit_toast("已加入待播清單");
      break;
    case CmdType::LoadLibrary: {
      Command p = c;
      p.a = int32_t(LibraryTab(c.a) == LibraryTab::Playlists ? sp::PageKind::MyPlaylists
                    : LibraryTab(c.a) == LibraryTab::Liked   ? sp::PageKind::SavedTracks
                                                             : sp::PageKind::RecentlyPlayed);
      p.c = 0;
      load_page(p);
      break;
    }
    case CmdType::LoadMore: load_page(c); break;
    case CmdType::LoadDetail: load_detail(c); break;
    case CmdType::Search: {
      auto* ev = new SearchEvt{uint16_t(c.b), c.s2, {}};
      ev->failed = !handle(api.search(c.s2, ev->results));
      emit(EvtType::SearchLoaded, 0, ev);
      break;
    }
    case CmdType::SearchMore: {
      auto type = sp::ItemType(c.a);
      sp::PageKind kind = type == sp::ItemType::Artist   ? sp::PageKind::SearchArtists
                          : type == sp::ItemType::Album  ? sp::PageKind::SearchAlbums
                          : type == sp::ItemType::Playlist ? sp::PageKind::SearchPlaylists
                                                           : sp::PageKind::SearchTracks;
      auto* ev = new PageEvt{uint16_t(c.b), kind, {}};
      ev->failed = !handle(api.searchMore(c.s2, type, uint32_t(c.c), ev->page));
      emit(EvtType::PageLoaded, 0, ev);
      break;
    }
    case CmdType::LoadDevices: {
      auto* ev = new DevicesEvt{uint16_t(c.b), {}};
      ev->failed = !handle(api.getDevices(ev->devices));
      emit(EvtType::Devices, 0, ev);
      break;
    }
    case CmdType::Transfer: handle(api.transfer(c.s1)); after_control(); break;
    case CmdType::LoadThumb:
      // a = (slot + 1) | generation << 8: the UI ignores a load it has since replaced.
      if (images_load_thumb(c.s1, uint8_t(c.a))) emit(EvtType::Cover, (c.a + 1) | ((c.c & 0xffff) << 8));
      break;
    default: break;
  }
}

void task(void*) {
  wifi_begin();
  wifi_start_time_sync();
  if (wifi_state() == WifiState::NoConfig) {
    offline_announced = true;
    emit(EvtType::Offline, 1);  // a=1: no WiFi configured
  }
  bool auth_checked = false;
  while (true) {
    bool nowOnline = wifi_state() == WifiState::Connected;
    if (nowOnline != online) {
      online = nowOnline;
      offline_announced = !online;
      emit(online ? EvtType::Online : EvtType::Offline);
      if (!online) https.close();
    }
    // The saved WiFi does not connect at boot (wrong password, AP gone): say so once.
    WifiState ws = wifi_state();
    if (!online && !offline_announced && ws != WifiState::NoConfig &&
        (ws == WifiState::Failed || sp::timeReached(now_ms(), 15000))) {
      offline_announced = true;
      emit(EvtType::Offline, 0);
    }
    if (online && !auth_checked && wifi_time_synced()) {
      auth_checked = true;
      logged_in = auth_load();
      if (logged_in) schedule_poll(0);
      else start_login(false);
    }
    if (login_done) {
      login_done = false;
      portal_stop();
      logged_in = true;
      emit(EvtType::LoginOk);
      schedule_poll(0);
    }
    portal_loop();
    if (!pending_code.empty()) exchange_pending_code();

    Command c;
    if (xQueueReceive(cmd_q, &c, pdMS_TO_TICKS(portal_active() ? 5 : 20)) == pdTRUE) {
      try {
        run(c);
      } catch (const std::bad_alloc&) {
        out_of_memory();
        try {
          fail_load(c);  // the screen waiting for it shows a retry
        } catch (const std::bad_alloc&) {
        }
      }
      delete c.uris;
    }
    if (logged_in && online && sp::timeReached(now_ms(), next_poll_at) && sp::timeReached(now_ms(), paused_until)) {
      try {
        poll();
      } catch (const std::bad_alloc&) {
        out_of_memory();
      }
    }
  }
}
}  // namespace

void backend_start() {
  cmd_q = xQueueCreate(10, sizeof(Command));
  evt_q = xQueueCreate(12, sizeof(Event));
  last_activity = millis();
  xTaskCreatePinnedToCore(task, "net", kTaskStack, nullptr, 1, &net_task, 0);
}

bool backend_send(const Command& cmd) {
  if (!cmd_q) return false;
  if (xQueueSend(cmd_q, &cmd, 0) == pdTRUE) return true;
  delete cmd.uris;
  return false;
}

bool backend_poll(Event& out) { return evt_q && xQueueReceive(evt_q, &out, 0) == pdTRUE; }

uint16_t backend_next_request_id() { return request_ids.fetch_add(1); }

#ifdef DEV_SHELL
void backend_dev_stack_report() {
  if (net_task) Serial.printf("[stack] net free=%u words\n", (unsigned)uxTaskGetStackHighWaterMark(net_task));
}
#endif
