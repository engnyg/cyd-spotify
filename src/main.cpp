// Bring-up firmware (Task 2): test pattern + touch calibration + heap log.
// Replaced by the real app in Task 15.
#include <Arduino.h>
#include <lvgl.h>

#include "hw/display.h"
#include "hw/touch.h"
#include "hw/touch_calib.h"
#include "sys/storage.h"

namespace {
lv_obj_t* touch_dot = nullptr;
uint32_t last_heap_log = 0;

void add_block(lv_obj_t* parent, int x, uint32_t color, const char* name) {
  lv_obj_t* b = lv_obj_create(parent);
  lv_obj_remove_style_all(b);
  lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(color), 0);
  lv_obj_set_style_border_color(b, lv_color_hex(0x808080), 0);
  lv_obj_set_style_border_width(b, 1, 0);
  lv_obj_set_pos(b, x, 40);
  lv_obj_set_size(b, 56, 70);
  lv_obj_t* l = lv_label_create(parent);
  lv_label_set_text(l, name);
  lv_obj_set_style_text_color(l, lv_color_white(), 0);
  lv_obj_set_pos(l, x + 4, 116);
}

void on_screen_touch(lv_event_t*) {
  lv_indev_t* indev = lv_indev_active();
  if (!indev) return;
  lv_point_t p;
  lv_indev_get_point(indev, &p);
  lv_obj_set_pos(touch_dot, p.x - 6, p.y - 6);
  lv_obj_set_hidden(touch_dot, false);
  Serial.printf("touch x=%d y=%d\n", (int)p.x, (int)p.y);
}

void build_test_pattern() {
  lv_obj_t* scr = lv_screen_active();
  lv_obj_set_style_bg_color(scr, lv_color_hex(0x404040), 0);
  lv_obj_t* tl = lv_label_create(scr);
  lv_label_set_text(tl, "TOP-LEFT");
  lv_obj_set_style_text_color(tl, lv_color_white(), 0);
  lv_obj_set_pos(tl, 4, 4);

  add_block(scr, 8, 0xFF0000, "RED");
  add_block(scr, 70, 0x00FF00, "GREEN");
  add_block(scr, 132, 0x0000FF, "BLUE");
  add_block(scr, 194, 0xFFFFFF, "WHITE");
  add_block(scr, 256, 0x000000, "BLACK");

  lv_obj_t* hint = lv_label_create(scr);
  lv_label_set_text(hint, "Touch anywhere: a yellow dot follows");
  lv_obj_set_style_text_color(hint, lv_color_white(), 0);
  lv_obj_set_pos(hint, 8, 190);

  touch_dot = lv_obj_create(scr);
  lv_obj_remove_style_all(touch_dot);
  lv_obj_set_size(touch_dot, 12, 12);
  lv_obj_set_style_radius(touch_dot, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(touch_dot, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(touch_dot, lv_color_hex(0xFFFF00), 0);
  lv_obj_set_hidden(touch_dot, true);

  lv_obj_add_event_cb(scr, on_screen_touch, LV_EVENT_PRESSING, nullptr);
  lv_obj_add_event_cb(scr, on_screen_touch, LV_EVENT_PRESSED, nullptr);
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
  if (held || !touch_calib_load()) {
    Serial.println("touch calibration: tap the 4 crosses");
    touch_calib_run();
  }
  build_test_pattern();
}

void loop() {
  display_tick();
  static uint32_t last_touch_log = 0;
  int rx, ry, rz;
  if (millis() - last_touch_log > 200 && touch::read_raw(rx, ry, rz)) {
    last_touch_log = millis();
    Serial.printf("raw touch x=%d y=%d z=%d\n", rx, ry, rz);
  }
  if (millis() - last_heap_log > 2000) {
    last_heap_log = millis();
    Serial.printf("heap free=%u min=%u largest=%u\n", (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap(),
                  (unsigned)ESP.getMaxAllocHeap());
  }
  delay(5);
}
