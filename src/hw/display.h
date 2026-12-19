// Display + touch + LVGL glue for the ESP32-2432S028R (spec 3.1).
#pragma once

#include <cstdint>

inline constexpr int kScreenW = 320;
inline constexpr int kScreenH = 240;

// Panel + backlight + touch + LVGL display/indev (landscape 320x240, one 320x20 draw buffer).
void display_init();
void display_set_brightness(uint8_t percent);
// Call from loop(): runs lv_timer_handler.
void display_tick();
bool display_touch_raw(int& x, int& y);
// Touch filter hook used by the power logic (Task 15): when it returns false the touch
// is swallowed (not passed to LVGL widgets).
using TouchFilter = bool (*)();
void display_set_touch_filter(TouchFilter filter);
