// Minimal SPI panel driver for the CYD (ILI9341 / ST7789 via common MIPI DCS commands).
// Pins: SCLK 14, MOSI 13, MISO 12, CS 15, DC 2 (HSPI). Landscape 320x240.
#pragma once

#include <cstdint>

namespace panel {

inline constexpr int kWidth = 320;
inline constexpr int kHeight = 240;

void init();
// Pixels are native little-endian RGB565 (as LVGL renders them); swapped on the wire.
void push_rect(int x, int y, int w, int h, const uint16_t* px);
void fill_rect(int x, int y, int w, int h, uint16_t color);
inline void fill(uint16_t color) { fill_rect(0, 0, kWidth, kHeight, color); }

}  // namespace panel
