#include "touch_cal.h"

#include <cstdlib>

namespace sp {
namespace {
constexpr int kMinSpan = 200;  // raw units between opposite targets; less means the taps were bogus
constexpr int kRawMax = 4095;

int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

// Four-corner calibration without outlier handling.
TouchCal computeStrict(const RawPoint raw[4]) {
  const RawPoint &tl = raw[0], &tr = raw[1], &bl = raw[2], &br = raw[3];
  TouchCal c{};
  c.badCorner = -1;
  // Which raw axis changes when moving left -> right?
  int dxOnX = std::abs((tr.x + br.x) - (tl.x + bl.x));
  int dxOnY = std::abs((tr.y + br.y) - (tl.y + bl.y));
  c.swapXY = dxOnY > dxOnX ? 1 : 0;
  auto alongX = [&](const RawPoint& p) { return c.swapXY ? p.y : p.x; };
  auto alongY = [&](const RawPoint& p) { return c.swapXY ? p.x : p.y; };
  c.a0 = static_cast<int16_t>((alongX(tl) + alongX(bl)) / 2);
  c.a1 = static_cast<int16_t>((alongX(tr) + alongX(br)) / 2);
  c.b0 = static_cast<int16_t>((alongY(tl) + alongY(tr)) / 2);
  c.b1 = static_cast<int16_t>((alongY(bl) + alongY(br)) / 2);
  // Every edge must span enough raw units, in the same direction as its opposite edge.
  auto edgeOk = [](int from1, int to1, int from2, int to2) {
    int d1 = to1 - from1, d2 = to2 - from2;
    return std::abs(d1) >= kMinSpan && std::abs(d2) >= kMinSpan && ((d1 > 0) == (d2 > 0));
  };
  bool horizontal = edgeOk(alongX(tl), alongX(tr), alongX(bl), alongX(br));
  bool vertical = edgeOk(alongY(tl), alongY(bl), alongY(tr), alongY(br));
  // Taps in the same column (or row) must agree within 20% of the span.
  auto aligned = [](int p, int q, int span) { return std::abs(p - q) * 5 <= std::abs(span); };
  int spanX = c.a1 - c.a0, spanY = c.b1 - c.b0;
  bool columns = aligned(alongX(tl), alongX(bl), spanX) && aligned(alongX(tr), alongX(br), spanX);
  bool rows = aligned(alongY(tl), alongY(tr), spanY) && aligned(alongY(bl), alongY(br), spanY);
  c.valid = (horizontal && vertical && columns && rows) ? 1 : 0;
  return c;
}

// Where corner k "should" be, given the other three (parallelogram completion).
RawPoint estimateCorner(const RawPoint raw[4], int k) {
  // Opposite corner pairs: TL(0)-BR(3), TR(1)-BL(2).
  static const int kOpp[4] = {3, 2, 1, 0};
  int o = kOpp[k];
  int s1 = (k == 0 || k == 3) ? 1 : 0;  // the two neighbours of k
  int s2 = (k == 0 || k == 3) ? 2 : 3;
  return RawPoint{int16_t(raw[s1].x + raw[s2].x - raw[o].x), int16_t(raw[s1].y + raw[s2].y - raw[o].y)};
}
}  // namespace

TouchCal computeTouchCal(const RawPoint raw[4]) {
  TouchCal c = computeStrict(raw);
  if (c.valid) return c;
  // A damaged panel can misread one corner. Replace the corner that deviates most from the
  // parallelogram of the other three, if the estimate is on the panel and the result is valid.
  int worst = -1;
  long worstDev = -1;
  for (int k = 0; k < 4; ++k) {
    RawPoint e = estimateCorner(raw, k);
    long dev = std::labs(long(e.x) - raw[k].x) + std::labs(long(e.y) - raw[k].y);
    if (dev > worstDev) {
      worstDev = dev;
      worst = k;
    }
  }
  RawPoint fixed[4] = {raw[0], raw[1], raw[2], raw[3]};
  RawPoint e = estimateCorner(raw, worst);
  if (e.x < 0 || e.x > kRawMax || e.y < 0 || e.y > kRawMax) return c;
  fixed[worst] = e;
  TouchCal r = computeStrict(fixed);
  if (!r.valid) return c;
  r.badCorner = static_cast<int8_t>(worst);
  return r;
}

bool mapTouch(const TouchCal& cal, int rawX, int rawY, int& x, int& y) {
  if (!cal.valid) return false;
  int ax = cal.swapXY ? rawY : rawX;
  int ay = cal.swapXY ? rawX : rawY;
  x = kCalLeft + (ax - cal.a0) * (kCalRight - kCalLeft) / (cal.a1 - cal.a0);
  y = kCalTop + (ay - cal.b0) * (kCalBottom - kCalTop) / (cal.b1 - cal.b0);
  x = clampi(x, 0, kScreenWidth - 1);
  y = clampi(y, 0, kScreenHeight - 1);
  return true;
}

}  // namespace sp
