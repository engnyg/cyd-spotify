// XPT2046 resistive touch on its own SPI bus (VSPI): CLK 25, MOSI 32, MISO 39, CS 33, IRQ 36.
#pragma once

#include <cstdint>

#include "touch_cal.h"

namespace touch {

void init();
// Raw 12-bit reading; false when not pressed (pressure below threshold).
bool read_raw(int& x, int& y, int& z);
void set_calibration(const sp::TouchCal& cal);
const sp::TouchCal& calibration();
// Calibrated screen point; false when not pressed or not calibrated.
bool read(int& x, int& y);

}  // namespace touch
