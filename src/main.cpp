// CYD Spotify remote: UI task (Arduino loop, core 1) + network task (backend, core 0).
#include <Arduino.h>
#include <lvgl.h>

#include <cstring>
#include <new>

#include "esp_heap_caps.h"
#include "esp_rom_sys.h"

#include "app/backend.h"
#include "app/images.h"
#include "hw/display.h"
#include "hw/touch_calib.h"
#include "sys/storage.h"
#include "ui/ui.h"

namespace {
#ifdef DEV_SHELL
void shell(const std::string& line) {
  Command c{};
  auto arg = [&](size_t from) { return line.size() > from ? line.substr(from) : std::string(); };
  if (line == "next") c.type = CmdType::Next;
  else if (line == "prev") c.type = CmdType::Prev;
  else if (line == "pp") c.type = CmdType::PlayPause;
  else if (line == "like") c.type = CmdType::ToggleLike;
  else if (line == "devices") c.type = CmdType::LoadDevices;
  else if (line == "login") c.type = CmdType::StartLogin;
  else if (line == "tls") c.type = CmdType::DevTls;
  else if (line.rfind("search ", 0) == 0) {
    c.type = CmdType::Search;
    strlcpy(c.s2, arg(7).c_str(), sizeof(c.s2));
  } else if (line == "show lib") {
    router_show(ScreenId::Library);
    return;
  } else if (line.rfind("show pl ", 0) == 0) {
    RouteArg a{};
    a.type = sp::ItemType::Playlist;
    strlcpy(a.id, arg(8).c_str(), sizeof(a.id));
    strlcpy(a.text, "test", sizeof(a.text));
    router_show(ScreenId::Detail, &a);
    return;
  } else if (line.rfind("scroll ", 0) == 0) {
    // Scrolls the active screen's first scrollable list by the given pixels (dev testing).
    lv_obj_t* scr = lv_screen_active();
    for (uint32_t i = 0; i < lv_obj_get_child_count(scr); ++i) {
      lv_obj_t* o = lv_obj_get_child(scr, i);
      if (lv_obj_has_flag(o, LV_OBJ_FLAG_SCROLLABLE) && lv_obj_get_scroll_dir(o) == LV_DIR_VER) {
        lv_obj_scroll_by(o, 0, -atoi(arg(7).c_str()), LV_ANIM_OFF);
        lv_obj_send_event(o, LV_EVENT_SCROLL_END, nullptr);
        break;
      }
    }
    return;
  } else if (line.rfind("show search ", 0) == 0) {
    RouteArg a{};
    strlcpy(a.text, arg(12).c_str(), sizeof(a.text));
    router_show(ScreenId::Search, &a);
    return;
  } else if (line == "show kb") {
    router_show(ScreenId::Keyboard);
    return;
  } else if (line == "home") {
    router_home();
    return;
  } else if (line == "heap") {
    Serial.printf("[stack] loop free=%u words\n", (unsigned)uxTaskGetStackHighWaterMark(nullptr));
    backend_dev_stack_report();
    Serial.printf("[heap] free=%u min=%u largest=%u (byte-addressable)\n",
                  (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT),
                  (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT),
                  (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
    return;
  } else {
    Serial.println("commands: next prev pp like devices login tls heap search <q> | show lib | show pl <id> | home");
    return;
  }
  Serial.printf("[shell] %s -> %s\n", line.c_str(), ui_send(c) ? "sent" : "queue full");
}

void on_alloc_failed(size_t size, uint32_t caps, const char* fn) {
  // Runs in the failing task: print only (no allocation).
  esp_rom_printf("[heap] ALLOC FAILED size=%u caps=0x%x in %s free=%u largest=%u\n", (unsigned)size, (unsigned)caps,
                 fn ? fn : "?", (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT),
                 (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
}

void dev_log(const Event& e) {
  if (e.type == EvtType::Playback) {
    auto* pb = static_cast<sp::Playback*>(e.payload);
    Serial.printf("[ui] playback '%s' / '%s' playing=%d dev='%s'\n", pb->title.c_str(), pb->subtitle.c_str(),
                  pb->isPlaying, pb->device.name.c_str());
  } else if (e.type == EvtType::Error) {
    Serial.printf("[ui] toast: %s\n", static_cast<std::string*>(e.payload)->c_str());
  }
}
#endif
}  // namespace

void setup() {
  Serial.begin(115200);
  delay(200);
#ifdef DEV_SHELL
  heap_caps_register_failed_alloc_callback(on_alloc_failed);
#endif
  Serial.printf("boot ok, free heap=%u\n", (unsigned)ESP.getFreeHeap());
  storage::begin();
  display_init();
  display_set_brightness(uint8_t(storage::getU32(storage::kBrightness, 80)));
  int rx, ry;
  bool held = display_touch_raw(rx, ry);  // touching the screen at boot forces recalibration
  if (held || !touch_calib_load()) touch_calib_run();
  images_init();
  theme_init();
#ifdef DEV_SHELL
  size_t before_np = heap_caps_get_free_size(MALLOC_CAP_8BIT);
#endif
  router_init();
#ifdef DEV_SHELL
  Serial.printf("[heap] now playing screen took %u bytes\n",
                (unsigned)(before_np - heap_caps_get_free_size(MALLOC_CAP_8BIT)));
#endif
  display_set_touch_filter(ui_touch_filter);
  backend_start();
}

void loop() {
  display_tick();
  Event e;
  int handled = 0;
  while (handled++ < 8 && backend_poll(e)) {
#ifdef DEV_SHELL
    dev_log(e);
#endif
    try {
      router_dispatch(e);
    } catch (const std::bad_alloc&) {
      ui_toast("記憶體不足");
    }
    event_free(e);
  }
  ui_power_tick();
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
