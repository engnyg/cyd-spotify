// CYD Spotify remote: UI task (Arduino loop, core 1) + network task (backend, core 0).
// Task 14 state: backend + status screen; the real screens arrive in Tasks 15-19.
#include <Arduino.h>
#include <lvgl.h>

#include <cstring>

#include "app/backend.h"
#include "app/images.h"
#include "fonts.h"
#include "hw/display.h"
#include "hw/touch_calib.h"
#include "sys/storage.h"

namespace {
lv_obj_t* status_label = nullptr;
lv_obj_t* cover_img = nullptr;

void build_screen() {
  lv_obj_t* scr = lv_screen_active();
  lv_obj_set_style_bg_color(scr, lv_color_hex(0x121212), 0);
  lv_obj_set_style_text_color(scr, lv_color_hex(0xeeeeee), 0);
  cover_img = lv_image_create(scr);
  lv_image_set_src(cover_img, images_cover());
  lv_obj_set_pos(cover_img, 10, 10);
  status_label = lv_label_create(scr);
  lv_obj_set_width(status_label, 300);
  lv_obj_set_pos(status_label, 10, 150);
  lv_label_set_text(status_label, "啟動中…");
}

void set_status(const std::string& s) {
  lv_label_set_text(status_label, s.c_str());
  Serial.printf("[ui] %s\n", s.c_str());
}

void handle_event(Event& e) {
  switch (e.type) {
    case EvtType::Playback: {
      auto* pb = static_cast<sp::Playback*>(e.payload);
      if (pb->hasItem)
        set_status(pb->title + "\n" + pb->subtitle + "\n" + (pb->isPlaying ? "播放中 · " : "暫停 · ") + pb->device.name);
      else set_status("沒有正在播放");
      break;
    }
    case EvtType::Cover:
      images_mark_updated(e.a);
      if (e.a == 0) lv_obj_invalidate(cover_img);
      break;
    case EvtType::Liked: Serial.printf("[ui] liked=%d\n", int(e.a)); break;
    case EvtType::Error: set_status(*static_cast<std::string*>(e.payload)); break;
    case EvtType::Online: Serial.println("[ui] online"); break;
    case EvtType::Offline: set_status(e.a ? "請先設定 WiFi" : "離線，重新連線中…"); break;
    case EvtType::NeedsLogin: set_status(e.a ? "需要重新登入" : "登入 Spotify"); break;
    case EvtType::PortalInfo: set_status("請打開 " + *static_cast<std::string*>(e.payload) + " 登入"); break;
    case EvtType::LoginOk: set_status("登入成功"); break;
    case EvtType::SearchLoaded: {
      auto* s = static_cast<SearchEvt*>(e.payload);
      for (auto& r : s->results.tracks.rows) Serial.printf("[ui] track %s | %s\n", r.title.c_str(), r.subtitle.c_str());
      break;
    }
    case EvtType::PageLoaded: {
      auto* p = static_cast<PageEvt*>(e.payload);
      Serial.printf("[ui] page kind=%d rows=%u total=%u next=%d\n", int(p->kind), (unsigned)p->page.rows.size(),
                    (unsigned)p->page.total, p->page.hasNext);
      break;
    }
    case EvtType::DetailLoaded: {
      auto* d = static_cast<DetailEvt*>(e.payload);
      Serial.printf("[ui] detail '%s' total=%u readable=%d rows=%u\n", d->header.title.c_str(), (unsigned)d->header.total,
                    d->header.itemsReadable, (unsigned)d->firstPage.rows.size());
      break;
    }
    case EvtType::Devices: {
      auto* d = static_cast<DevicesEvt*>(e.payload);
      for (auto& x : d->devices) Serial.printf("[ui] device %s active=%d\n", x.name.c_str(), x.isActive);
      break;
    }
    default: break;
  }
  event_free(e);
}

#ifdef DEV_SHELL
void shell(const std::string& line) {
  Command c{};
  auto arg = [&](size_t from) { return line.size() > from ? line.substr(from) : std::string(); };
  if (line == "next") c.type = CmdType::Next;
  else if (line == "prev") c.type = CmdType::Prev;
  else if (line == "pp") c.type = CmdType::PlayPause;
  else if (line == "like") c.type = CmdType::ToggleLike;
  else if (line == "devices") c.type = CmdType::LoadDevices;
  else if (line == "lib") c.type = CmdType::LoadLibrary;
  else if (line == "login") c.type = CmdType::StartLogin;
  else if (line == "tls") c.type = CmdType::DevTls;
  else if (line.rfind("search ", 0) == 0) {
    c.type = CmdType::Search;
    strlcpy(c.s2, arg(7).c_str(), sizeof(c.s2));
  } else if (line.rfind("playlist ", 0) == 0) {
    c.type = CmdType::LoadDetail;
    c.a = int32_t(sp::ItemType::Playlist);
    strlcpy(c.s1, arg(9).c_str(), sizeof(c.s1));
  } else if (line == "heap") {
    Serial.printf("[heap] free=%u min=%u largest=%u\n", (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap(),
                  (unsigned)ESP.getMaxAllocHeap());
    return;
  } else {
    Serial.println("commands: next prev pp like devices lib login tls heap search <q> playlist <id>");
    return;
  }
  c.b = backend_next_request_id();
  Serial.printf("[shell] %s -> %s\n", line.c_str(), backend_send(c) ? "sent" : "queue full");
}
#endif
}  // namespace

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.printf("boot ok, free heap=%u\n", (unsigned)ESP.getFreeHeap());
  storage::begin();
  display_init();
  int rx, ry;
  bool held = display_touch_raw(rx, ry);  // touching the screen at boot forces recalibration
  if (held || !touch_calib_load()) touch_calib_run();
  images_init();
  build_screen();
  backend_start();
}

void loop() {
  display_tick();
  Event e;
  while (backend_poll(e)) handle_event(e);
#ifdef DEV_SHELL
  static std::string line;
  while (Serial.available()) {
    char ch = char(Serial.read());
    if (ch == '\n' || ch == '\r') {
      if (!line.empty()) shell(line);
      line.clear();
    } else {
      line += ch;
    }
  }
#endif
  delay(5);
}
