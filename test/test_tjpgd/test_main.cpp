// TJpgDec scaling must average pixels, not scramble them (review finding C2).
#include <unity.h>

#include <cstdlib>
#include <cstring>

#include "test_jpeg.h"

extern "C" {
#include "tjpgd.h"
}

void setUp() {}
void tearDown() {}

namespace {
struct Ctx {
  const unsigned char* data;
  size_t len, pos;
  uint16_t* out;
  int outW;
};

size_t in_func(JDEC* jd, uint8_t* buf, size_t n) {
  Ctx* c = static_cast<Ctx*>(jd->device);
  if (c->pos + n > c->len) n = c->len - c->pos;
  if (buf) memcpy(buf, c->data + c->pos, n);
  c->pos += n;
  return n;
}

int out_func(JDEC* jd, void* bitmap, JRECT* r) {
  Ctx* c = static_cast<Ctx*>(jd->device);
  const uint16_t* src = static_cast<const uint16_t*>(bitmap);
  int w = r->right - r->left + 1;
  for (int y = r->top; y <= r->bottom; ++y)
    for (int x = r->left; x <= r->right; ++x) c->out[y * c->outW + x] = src[(y - r->top) * w + (x - r->left)];
  return 1;
}

void decode(uint8_t scale, uint16_t* out, int outW) {
  static uint8_t pool[4096];
  Ctx c{kGradientJpeg, sizeof(kGradientJpeg), 0, out, outW};
  JDEC jd;
  TEST_ASSERT_EQUAL(JDR_OK, jd_prepare(&jd, in_func, pool, sizeof(pool), &c));
  TEST_ASSERT_EQUAL(64, jd.width);
  TEST_ASSERT_EQUAL(JDR_OK, jd_decomp(&jd, out_func, scale));
}

void rgb(uint16_t p, int& r, int& g, int& b) {
  r = (p >> 11) & 0x1F;
  g = (p >> 5) & 0x3F;
  b = p & 0x1F;
}
}  // namespace

static void test_half_scale_matches_box_average() {
  static uint16_t full[64 * 64], half[32 * 32];
  decode(0, full, 64);
  decode(1, half, 32);
  long err = 0;
  for (int y = 0; y < 32; ++y) {
    for (int x = 0; x < 32; ++x) {
      int sr = 0, sg = 0, sb = 0;
      for (int dy = 0; dy < 2; ++dy)
        for (int dx = 0; dx < 2; ++dx) {
          int r, g, b;
          rgb(full[(2 * y + dy) * 64 + 2 * x + dx], r, g, b);
          sr += r;
          sg += g;
          sb += b;
        }
      int r, g, b;
      rgb(half[y * 32 + x], r, g, b);
      err += std::abs(r - sr / 4) + std::abs(g - sg / 4) / 2 + std::abs(b - sb / 4);
    }
  }
  // Mean error per pixel (5-bit units, summed over channels): rounding differences only.
  TEST_ASSERT_LESS_THAN(3 * 32 * 32, err);
}

static void test_colour_order() {
  // Top-right corner of the gradient is red-ish (R high), bottom-left green-ish (G high).
  static uint16_t full[64 * 64];
  decode(0, full, 64);
  int r, g, b;
  rgb(full[2 * 64 + 61], r, g, b);
  TEST_ASSERT_TRUE(r > 25 && g < 10);
  rgb(full[61 * 64 + 2], r, g, b);
  TEST_ASSERT_TRUE(g > 50 && r < 5);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_colour_order);
  RUN_TEST(test_half_scale_matches_box_average);
  return UNITY_END();
}
