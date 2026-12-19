// Prototype firmware (Task 3): WiFi + TLS + cover decode with heap measurements.
// Replaced by the real app in Task 15.
#include <Arduino.h>
#include <WiFi.h>
#include <lvgl.h>

#include "app/images.h"
#include "app_config.h"
#include "hw/display.h"
#include "hw/touch.h"
#include "hw/touch_calib.h"
#include "secrets.h"
#include "sys/https.h"
#include "sys/storage.h"

namespace {
Https https;
lv_obj_t* status_label = nullptr;
lv_obj_t* cover_img = nullptr;
lv_obj_t* thumb_img = nullptr;
uint32_t heap_min_seen = UINT32_MAX;

void log_heap(const char* stage) {
  uint32_t freeh = ESP.getFreeHeap(), minh = ESP.getMinFreeHeap(), largest = ESP.getMaxAllocHeap();
  if (minh < heap_min_seen) heap_min_seen = minh;
  Serial.printf("[heap] %-14s free=%u min=%u largest=%u\n", stage, (unsigned)freeh, (unsigned)minh,
                (unsigned)largest);
}

void status(const char* text) {
  Serial.printf("[status] %s\n", text);
  lv_label_set_text(status_label, text);
  for (int i = 0; i < 5; ++i) {
    display_tick();
    delay(5);
  }
}

void build_screen() {
  lv_obj_t* scr = lv_screen_active();
  lv_obj_set_style_bg_color(scr, lv_color_hex(0x121212), 0);
  cover_img = lv_image_create(scr);
  lv_image_set_src(cover_img, images_cover());
  lv_obj_set_pos(cover_img, 10, 10);
  thumb_img = lv_image_create(scr);
  lv_image_set_src(thumb_img, images_thumb(0));
  lv_obj_set_pos(thumb_img, 154, 10);
  status_label = lv_label_create(scr);
  lv_obj_set_style_text_color(status_label, lv_color_white(), 0);
  lv_obj_set_width(status_label, 300);
  lv_obj_set_pos(status_label, 10, 160);
  lv_label_set_text(status_label, "booting");
}

bool connect_wifi() {
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 20000) {
    display_tick();
    delay(50);
  }
  return WiFi.status() == WL_CONNECTED;
}

bool sync_time() {
  configTzTime(cfg::kTimeZone, "pool.ntp.org", "time.google.com");
  uint32_t start = millis();
  while (time(nullptr) < 1700000000 && millis() - start < 15000) {
    display_tick();
    delay(100);
  }
  return time(nullptr) >= 1700000000;
}

void run_prototype() {
  log_heap("boot");
  status("WiFi connecting...");
  if (!connect_wifi()) {
    status("WiFi FAILED");
    return;
  }
  Serial.printf("[wifi] ip=%s rssi=%d\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());
  log_heap("wifi");
  status("Time sync...");
  if (!sync_time()) {
    status("SNTP FAILED");
    return;
  }
  log_heap("sntp");

  status("api.spotify.com ...");
  if (https.begin(cfg::kApiHost)) {
    int st = https.request("GET", "/v1/me", nullptr, nullptr, nullptr, nullptr);
    Serial.printf("[api] GET /v1/me -> %d %s\n", st, st == 401 ? "(api 401 ok)" : "");
    log_heap("api tls");
    st = https.request("GET", "/v1/me", nullptr, nullptr, nullptr, nullptr);
    Serial.printf("[api] keep-alive GET /v1/me -> %d reused=%d\n", st, https.reused());
  } else {
    Serial.println("[api] TLS connect failed");
  }

  status("Cover download...");
  for (int i = 0; i < 3; ++i) {
    uint32_t t0 = millis();
    bool ok = images_load_cover(https, cfg::kDevCoverUrl);
    Serial.printf("[img] cover #%d ok=%d in %lu ms\n", i, ok, (unsigned long)(millis() - t0));
    log_heap("cover");
  }
  lv_obj_invalidate(cover_img);
  uint32_t t1 = millis();
  bool tok = images_load_thumb(https, cfg::kDevThumbUrl, 0);
  Serial.printf("[img] thumb ok=%d in %lu ms\n", tok, (unsigned long)(millis() - t1));
  lv_obj_invalidate(thumb_img);
  log_heap("thumb");
  https.close();
  log_heap("closed");
  char buf[96];
  snprintf(buf, sizeof(buf), "Done. heap min=%u largest=%u", (unsigned)heap_min_seen, (unsigned)ESP.getMaxAllocHeap());
  status(buf);
}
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
  run_prototype();
}

void loop() {
  display_tick();
  static uint32_t last = 0;
  if (millis() - last > 5000) {
    last = millis();
    log_heap("idle");
  }
  delay(5);
}
