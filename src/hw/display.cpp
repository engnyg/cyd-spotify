#include "display.h"

#include <Arduino.h>
#include <esp_heap_caps.h>
#include <lvgl.h>

#include "panel.h"
#include "touch.h"

namespace {
constexpr int kBacklightPin = 21;
constexpr int kBufLines = 20;
lv_display_t* disp = nullptr;
lv_indev_t* indev = nullptr;
TouchFilter touch_filter = nullptr;
uint16_t* draw_buf = nullptr;  // allocated in display_init() (see images.cpp)

void flush_cb(lv_display_t* d, const lv_area_t* area, uint8_t* px) {
  panel::push_rect(area->x1, area->y1, lv_area_get_width(area), lv_area_get_height(area),
                   reinterpret_cast<const uint16_t*>(px));
  lv_display_flush_ready(d);
}

void touch_cb(lv_indev_t*, lv_indev_data_t* data) {
  int x, y;
  if (touch::read(x, y)) {
    if (touch_filter && !touch_filter()) {
      data->state = LV_INDEV_STATE_RELEASED;
      return;
    }
    data->point.x = x;
    data->point.y = y;
    data->state = LV_INDEV_STATE_PRESSED;
  } else {
    data->state = LV_INDEV_STATE_RELEASED;
  }
}

uint32_t tick_cb() { return millis(); }
}  // namespace

void display_init() {
  ledcAttach(kBacklightPin, 12000, 8);
  display_set_brightness(80);
  panel::init();
  panel::fill(0x0000);
  touch::init();

  lv_init();
  lv_tick_set_cb(tick_cb);
  disp = lv_display_create(kScreenW, kScreenH);
  lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565);
  lv_display_set_flush_cb(disp, flush_cb);
  const size_t buf_bytes = kScreenW * kBufLines * 2;
  draw_buf = static_cast<uint16_t*>(heap_caps_malloc(buf_bytes, MALLOC_CAP_DMA | MALLOC_CAP_8BIT));
  lv_display_set_buffers(disp, draw_buf, nullptr, buf_bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);

  indev = lv_indev_create();
  lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(indev, touch_cb);
}

void display_set_brightness(uint8_t percent) {
  if (percent > 100) percent = 100;
  ledcWrite(kBacklightPin, percent * 255 / 100);
}

void display_tick() { lv_timer_handler(); }

bool display_touch_raw(int& x, int& y) {
  int z;
  return touch::read_raw(x, y, z);
}

void display_set_touch_filter(TouchFilter filter) { touch_filter = filter; }
