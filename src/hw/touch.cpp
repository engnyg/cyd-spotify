#include "touch.h"

#include <Arduino.h>
#include <SPI.h>

namespace touch {
namespace {
constexpr int kClk = 25, kMosi = 32, kMiso = 39, kCs = 33, kIrq = 36;
constexpr int kPressureThreshold = 400;
SPIClass spi(VSPI);
const SPISettings kSettings(2000000, MSBFIRST, SPI_MODE0);
sp::TouchCal cal{};

int16_t best_two_avg(int16_t a, int16_t b, int16_t c) {
  int16_t da = abs(a - b), db = abs(a - c), dc = abs(c - b);
  if (da <= db && da <= dc) return (a + b) >> 1;
  if (db <= da && db <= dc) return (a + c) >> 1;
  return (b + c) >> 1;
}
}  // namespace

void init() {
  pinMode(kCs, OUTPUT);
  digitalWrite(kCs, HIGH);
  pinMode(kIrq, INPUT);
  spi.begin(kClk, kMiso, kMosi, -1);
}

bool read_raw(int& x, int& y, int& z) {
  int16_t d[6];
  spi.beginTransaction(kSettings);
  digitalWrite(kCs, LOW);
  spi.transfer(0xB1);  // Z1
  int16_t z1 = spi.transfer16(0xC1) >> 3;
  int16_t z2 = spi.transfer16(0x91) >> 3;  // Z2, then start X
  z = z1 + 4095 - z2;
  bool pressed = z1 > 0 && z >= kPressureThreshold;
  if (pressed) {
    spi.transfer16(0x91);  // first X is noisy
    d[0] = spi.transfer16(0xD1) >> 3;
    d[1] = spi.transfer16(0x91) >> 3;
    d[2] = spi.transfer16(0xD1) >> 3;
    d[3] = spi.transfer16(0x91) >> 3;
  }
  d[4] = spi.transfer16(0xD0) >> 3;  // last Y, power down
  d[5] = spi.transfer16(0) >> 3;
  digitalWrite(kCs, HIGH);
  spi.endTransaction();
  if (!pressed) return false;
  x = best_two_avg(d[0], d[2], d[4]);
  y = best_two_avg(d[1], d[3], d[5]);
  return true;
}

void set_calibration(const sp::TouchCal& c) { cal = c; }
const sp::TouchCal& calibration() { return cal; }

bool read(int& x, int& y) {
  int rx, ry, rz;
  if (!read_raw(rx, ry, rz)) return false;
  return sp::mapTouch(cal, rx, ry, x, y);
}

}  // namespace touch
