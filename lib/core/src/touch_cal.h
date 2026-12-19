// Resistive-touch calibration math (four-corner taps -> linear mapping).
#pragma once

#include <cstdint>

namespace sp {

struct RawPoint {
  int16_t x, y;
};

// Stored in NVS as a blob; keep it POD.
struct TouchCal {
  int16_t a0, a1;  // raw value (on the axis that follows screen x) at screen x = 20 and x = 300
  int16_t b0, b1;  // raw value (on the axis that follows screen y) at screen y = 20 and y = 220
  uint8_t swapXY;  // 1 when raw y follows screen x
  uint8_t valid;
  int8_t badCorner;  // -1, or the index of a corner that was replaced by an estimate (damaged panel)
};

inline constexpr int kCalLeft = 20, kCalRight = 300, kCalTop = 20, kCalBottom = 220;
inline constexpr int kScreenWidth = 320, kScreenHeight = 240;

// raw[0..3] = taps on TL(20,20), TR(300,20), BL(20,220), BR(300,220).
TouchCal computeTouchCal(const RawPoint raw[4]);
// Maps a raw reading to clamped screen coordinates. False when the calibration is invalid.
bool mapTouch(const TouchCal& cal, int rawX, int rawY, int& x, int& y);

}  // namespace sp
