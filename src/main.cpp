// CYD Spotify remote: UI task (Arduino loop, core 1) + network task (backend, core 0).
#include <Arduino.h>
#include <lvgl.h>

#include <cstring>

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
  } else if (line == "heap") {
    Serial.printf("[heap] free=%u min=%u largest=%u\n", (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap(),
                  (unsigned)ESP.getMaxAllocHeap());
    return;
  } else {
    Serial.println("commands: next prev pp like devices login tls heap search <q>");
    return;
  }
  Serial.printf("[shell] %s -> %s\n", line.c_str(), ui_send(c) ? "sent" : "queue full");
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
  Serial.printf("boot ok, free heap=%u\n", (unsigned)ESP.getFreeHeap());
  storage::begin();
  display_init();
  display_set_brightness(uint8_t(storage::getU32(storage::kBrightness, 80)));
  int rx, ry;
  bool held = display_touch_raw(rx, ry);  // touching the screen at boot forces recalibration
  if (held || !touch_calib_load()) touch_calib_run();
  images_init();
  theme_init();
  router_init();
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
    router_dispatch(e);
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
