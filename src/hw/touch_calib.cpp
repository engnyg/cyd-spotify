#include "touch_calib.h"

#include <Arduino.h>

#include <algorithm>

#include "panel.h"
#include "sys/storage.h"
#include "touch.h"

namespace {
constexpr uint16_t kBlack = 0x0000, kWhite = 0xFFFF, kGreen = 0x07E0;

void draw_cross(int x, int y, uint16_t color) {
  panel::fill_rect(x - 10, y, 21, 1, color);
  panel::fill_rect(x, y - 10, 1, 21, color);
}

int16_t median(int16_t* v, int n) {
  std::sort(v, v + n);
  return v[n / 2];
}

// Waits for a press held for a few samples; returns the median of the firmest samples.
// Light pressure on a resistive panel pulls readings toward the centre, so only samples
// with at least 75% of the press's peak pressure are used.
sp::RawPoint wait_tap() {
  constexpr int kMinSamples = 6, kMax = 96;
  while (true) {
    int x, y, z;
    while (!touch::read_raw(x, y, z)) delay(10);
    int16_t xs[kMax], ys[kMax], zs[kMax];
    int n = 0, zmax = 0;
    uint32_t released_at = 0;
    while (true) {
      if (touch::read_raw(x, y, z)) {
        if (n < kMax) {
          xs[n] = int16_t(x);
          ys[n] = int16_t(y);
          zs[n] = int16_t(z);
          if (z > zmax) zmax = z;
          ++n;
        }
        released_at = 0;
      } else {
        if (!released_at) released_at = millis();
        if (millis() - released_at > 150) break;
      }
      delay(10);
    }
    int16_t fx[kMax], fy[kMax];
    int m = 0;
    for (int i = 0; i < n; ++i) {
      if (zs[i] * 4 >= zmax * 3) {
        fx[m] = xs[i];
        fy[m] = ys[i];
        ++m;
      }
    }
    Serial.printf("tap: %d samples, %d firm, zmax=%d\n", n, m, zmax);
    if (m >= kMinSamples) return sp::RawPoint{median(fx, m), median(fy, m)};
    Serial.println("tap too short, tap again");
  }
}
}  // namespace

bool touch_calib_run() {
  const int tx[4] = {sp::kCalLeft, sp::kCalRight, sp::kCalLeft, sp::kCalRight};
  const int ty[4] = {sp::kCalTop, sp::kCalTop, sp::kCalBottom, sp::kCalBottom};
  while (true) {
    sp::RawPoint raw[4];
    panel::fill(kBlack);
    for (int i = 0; i < 4; ++i) {
      draw_cross(tx[i], ty[i], kWhite);
      raw[i] = wait_tap();
      Serial.printf("calib %d raw=(%d,%d)\n", i, raw[i].x, raw[i].y);
      draw_cross(tx[i], ty[i], kGreen);
      delay(200);
    }
    sp::TouchCal cal = sp::computeTouchCal(raw);
    if (cal.valid) {
      Serial.printf("calibration ok (estimated corner: %d)\n", cal.badCorner);
      touch::set_calibration(cal);
      panel::fill(kBlack);
      return storage::putBlob(storage::kTouchCal, &cal, sizeof(cal));
    }
    Serial.println("calibration rejected, retrying");
  }
}

bool touch_calib_load() {
  sp::TouchCal cal{};
  if (storage::getBlob(storage::kTouchCal, &cal, sizeof(cal)) != sizeof(cal) || !cal.valid) return false;
  touch::set_calibration(cal);
  return true;
}
