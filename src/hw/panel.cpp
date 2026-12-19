#include "panel.h"

#include <Arduino.h>
#include <SPI.h>

#ifndef CYD_INVERT
#define CYD_INVERT 0
#endif
#ifndef CYD_BGR
#define CYD_BGR 1
#endif
// MADCTL rotation bits for landscape: MV (0x20). 0xE0 (MV|MX|MY) is the same landscape turned 180 degrees.
#ifndef CYD_MADCTL_ROT
#define CYD_MADCTL_ROT 0x20
#endif

namespace panel {
namespace {
constexpr int kSclk = 14, kMosi = 13, kMiso = 12, kCs = 15, kDc = 2;
constexpr uint32_t kSpiHz = 40000000;
SPIClass spi(HSPI);
const SPISettings kSettings(kSpiHz, MSBFIRST, SPI_MODE0);

void command(uint8_t c) {
  digitalWrite(kDc, LOW);
  spi.write(c);
  digitalWrite(kDc, HIGH);
}

void write_reg(uint8_t c, const uint8_t* data = nullptr, size_t n = 0) {
  spi.beginTransaction(kSettings);
  digitalWrite(kCs, LOW);
  command(c);
  if (n) spi.writeBytes(data, n);
  digitalWrite(kCs, HIGH);
  spi.endTransaction();
}

// Caller holds the transaction and CS.
void window(int x, int y, int w, int h) {
  const uint16_t x1 = x + w - 1, y1 = y + h - 1;
  uint8_t ca[4] = {uint8_t(x >> 8), uint8_t(x), uint8_t(x1 >> 8), uint8_t(x1)};
  uint8_t ra[4] = {uint8_t(y >> 8), uint8_t(y), uint8_t(y1 >> 8), uint8_t(y1)};
  command(0x2A);
  spi.writeBytes(ca, 4);
  command(0x2B);
  spi.writeBytes(ra, 4);
  command(0x2C);
}
}  // namespace

void init() {
  pinMode(kCs, OUTPUT);
  pinMode(kDc, OUTPUT);
  digitalWrite(kCs, HIGH);
  digitalWrite(kDc, HIGH);
  spi.begin(kSclk, kMiso, kMosi, -1);
  write_reg(0x01);  // SWRESET
  delay(150);
  write_reg(0x11);  // SLPOUT
  delay(120);
  const uint8_t colmod = 0x55;  // 16-bit RGB565
  write_reg(0x3A, &colmod, 1);
  const uint8_t madctl = uint8_t(CYD_MADCTL_ROT | (CYD_BGR ? 0x08 : 0x00));
  write_reg(0x36, &madctl, 1);
  write_reg(CYD_INVERT ? 0x21 : 0x20);  // INVON / INVOFF
  write_reg(0x13);                      // NORON
  write_reg(0x29);                      // DISPON
  delay(20);
}

void push_rect(int x, int y, int w, int h, const uint16_t* px) {
  spi.beginTransaction(kSettings);
  digitalWrite(kCs, LOW);
  window(x, y, w, h);
  spi.writePixels(px, uint32_t(w) * h * 2);
  digitalWrite(kCs, HIGH);
  spi.endTransaction();
}

void fill_rect(int x, int y, int w, int h, uint16_t color) {
  uint16_t line[kWidth];
  for (int i = 0; i < w; ++i) line[i] = color;
  spi.beginTransaction(kSettings);
  digitalWrite(kCs, LOW);
  window(x, y, w, h);
  for (int r = 0; r < h; ++r) spi.writePixels(line, uint32_t(w) * 2);
  digitalWrite(kCs, HIGH);
  spi.endTransaction();
}

}  // namespace panel
