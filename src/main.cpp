// Prototype firmware (Tasks 11-13): fonts + flash budget, WiFi, Spotify login and a serial dev shell.
// Replaced by the real app in Task 15.
#include <Arduino.h>
#include <lvgl.h>

#include "app/images.h"
#include "app_config.h"
#include "fonts.h"
#include "hw/display.h"
#include "hw/touch_calib.h"
#include "icons.h"
#include "spotify/api.h"
#include "spotify/auth.h"
#include "sys/https.h"
#include "sys/portal.h"
#include "sys/storage.h"
#include "sys/wifi_mgr.h"
#include "zhuyin_dict.h"

// Keep every font and the dictionary linked, so the flash report shows the full budget.
static const void* volatile kKeepLinked[] = {&font_cjk_16,   &font_latin_12, &font_latin_14, &font_latin_18,
                                             &font_latin_18b, &font_icons_22, &font_icons_28, zhuyin_dict_blob};

namespace {
Https https;
Api api(https);
lv_obj_t* status_label = nullptr;
lv_obj_t* title_label = nullptr;
lv_obj_t* cover_img = nullptr;

void status(const std::string& text) {
  Serial.printf("[status] %s\n", text.c_str());
  lv_label_set_text(status_label, text.c_str());
}

void build_screen() {
  lv_obj_t* scr = lv_screen_active();
  lv_obj_set_style_bg_color(scr, lv_color_hex(0x121212), 0);
  lv_obj_set_style_text_color(scr, lv_color_hex(0xeeeeee), 0);
  cover_img = lv_image_create(scr);
  lv_image_set_src(cover_img, images_cover());
  lv_obj_set_pos(cover_img, 10, 10);
  title_label = lv_label_create(scr);
  lv_obj_set_style_text_font(title_label, &font_latin_18b, 0);
  lv_obj_set_width(title_label, 150);
  lv_obj_set_pos(title_label, 154, 10);
  lv_label_set_text(title_label, "晴天\n周杰倫");
  lv_obj_t* icons = lv_label_create(scr);
  lv_obj_set_style_text_font(icons, &font_icons_28, 0);
  lv_obj_set_style_text_color(icons, lv_color_hex(0x1ed760), 0);
  lv_obj_set_pos(icons, 154, 80);
  lv_label_set_text(icons, ICON_SKIP_PREVIOUS " " ICON_PLAY_ARROW " " ICON_SKIP_NEXT " " ICON_FAVORITE);
  lv_obj_t* zh = lv_label_create(scr);
  lv_obj_set_pos(zh, 10, 150);
  lv_label_set_text(zh, "注音 ㄓㄡ ㄐㄧㄝˊ ㄌㄨㄣˊ ／ 日本語 夜に駆ける / Beyoncé");
  status_label = lv_label_create(scr);
  lv_obj_set_width(status_label, 300);
  lv_obj_set_pos(status_label, 10, 180);
  lv_label_set_text(status_label, "booting");
}

std::string on_auth_code(const std::string& code, const std::string& verifier) {
  sp::TokenApply r = auth_exchange(https, code, verifier);
  if (r == sp::TokenApply::Ok) {
    status("登入成功");
    return "";
  }
  return r == sp::TokenApply::NeedsRelogin ? "Spotify 拒絕了這次登入，請重新按「登入 Spotify」。"
                                            : "連不上 Spotify，請稍後再試。";
}

void show_playback() {
  sp::Playback pb;
  ApiResult r = api.getPlayback(pb);
  Serial.printf("[pb] kind=%d status=%d hasItem=%d playing=%d '%s' / '%s' / '%s' dev='%s' vol=%d %u/%u ms\n",
                int(r.kind), r.status, pb.hasItem, pb.isPlaying, pb.title.c_str(), pb.subtitle.c_str(),
                pb.album.c_str(), pb.device.name.c_str(), pb.device.volumePercent, (unsigned)pb.progressMs,
                (unsigned)pb.durationMs);
  if (!pb.hasItem) {
    status(r.ok() ? "沒有正在播放" : sp::errorToast(r.kind, r.delayMs));
    return;
  }
  lv_label_set_text(title_label, (pb.title + "\n" + pb.subtitle).c_str());
  if (!pb.coverUrl300.empty() && images_load_cover(https, pb.coverUrl300.c_str())) lv_obj_invalidate(cover_img);
  status(std::string(pb.isPlaying ? "播放中：" : "暫停：") + pb.device.name);
}

void print_page(const char* label, const sp::Page& p) {
  Serial.printf("  %s (%u rows, total %u):\n", label, (unsigned)p.rows.size(), (unsigned)p.total);
  for (size_t i = 0; i < p.rows.size() && i < 3; ++i)
    Serial.printf("    %s | %s\n", p.rows[i].title.c_str(), p.rows[i].subtitle.c_str());
}

void shell(const std::string& line) {
  ApiResult r;
  if (line == "login") {
    portal_start(on_auth_code);
    status("請用手機打開 " + portal_url() + " 或 " + portal_ip_url());
    return;
  } else if (line == "pb") {
    show_playback();
    return;
  } else if (line == "next") {
    r = api.next();
  } else if (line == "prev") {
    r = api.previous();
  } else if (line == "pause") {
    r = api.pause();
  } else if (line == "play") {
    r = api.play();
  } else if (line == "devices") {
    std::vector<sp::Device> d;
    r = api.getDevices(d);
    for (auto& x : d) Serial.printf("  %s type=%d active=%d\n", x.name.c_str(), int(x.type), x.isActive);
  } else if (line.rfind("search ", 0) == 0) {
    sp::SearchResults s;
    r = api.search(line.substr(7), s);
    print_page("tracks", s.tracks);
    print_page("artists", s.artists);
    print_page("albums", s.albums);
    print_page("playlists", s.playlists);
  } else if (line == "playlists") {
    sp::Page p;
    r = api.myPlaylists(0, p);
    print_page("my playlists", p);
  } else if (line == "heap") {
  } else {
    Serial.println("commands: login pb next prev pause play devices playlists heap search <q>");
    return;
  }
  Serial.printf("[shell] %s -> kind=%d status=%d heap free=%u min=%u\n", line.c_str(), int(r.kind), r.status,
                (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap());
}
}  // namespace

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.printf("boot ok, free heap=%u, keep=%p\n", (unsigned)ESP.getFreeHeap(), kKeepLinked[0]);
  storage::begin();
  display_init();
  int rx, ry;
  bool held = display_touch_raw(rx, ry);
  if (held || !touch_calib_load()) touch_calib_run();
  images_init();
  build_screen();
  display_tick();

  wifi_begin();
  uint32_t start = millis();
  while (wifi_state() != WifiState::Connected && millis() - start < 20000) {
    display_tick();
    delay(50);
  }
  if (wifi_state() != WifiState::Connected) {
    status("WiFi 連線失敗");
    return;
  }
  wifi_start_time_sync();
  while (!wifi_time_synced() && millis() - start < 35000) {
    display_tick();
    delay(100);
  }
  if (auth_load()) {
    status("已登入，輸入 pb 讀取播放狀態");
    show_playback();
  } else {
    shell("login");
  }
}

void loop() {
  display_tick();
  portal_loop();
  static std::string line;
  while (Serial.available()) {
    char c = char(Serial.read());
    if (c == '\n' || c == '\r') {
      if (!line.empty()) shell(line);
      line.clear();
    } else {
      line += c;
    }
  }
  delay(5);
}
