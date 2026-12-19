#include <unity.h>

#include "touch_cal.h"

using namespace sp;

void setUp() {}
void tearDown() {}

// Targets are TL(20,20) TR(300,20) BL(20,220) BR(300,220) on a 320x240 screen.

static void test_straight_axes() {
  // raw x grows left->right, raw y grows top->bottom.
  RawPoint raw[4] = {{400, 500}, {3600, 520}, {380, 3500}, {3620, 3480}};
  TouchCal c = computeTouchCal(raw);
  int x, y;
  TEST_ASSERT_TRUE(mapTouch(c, 400, 500, x, y));
  TEST_ASSERT_INT_WITHIN(3, 20, x);
  TEST_ASSERT_INT_WITHIN(3, 20, y);
  TEST_ASSERT_TRUE(mapTouch(c, 3610, 3490, x, y));
  TEST_ASSERT_INT_WITHIN(3, 300, x);
  TEST_ASSERT_INT_WITHIN(3, 220, y);
  TEST_ASSERT_TRUE(mapTouch(c, 2000, 2000, x, y));
  TEST_ASSERT_INT_WITHIN(4, 160, x);
  TEST_ASSERT_INT_WITHIN(4, 120, y);
}

static void test_swapped_and_inverted() {
  // raw y follows screen x (inverted), raw x follows screen y.
  RawPoint raw[4] = {{300, 3700}, {310, 260}, {3800, 3690}, {3790, 250}};
  TouchCal c = computeTouchCal(raw);
  TEST_ASSERT_TRUE(c.swapXY);
  int x, y;
  TEST_ASSERT_TRUE(mapTouch(c, 300, 3700, x, y));
  TEST_ASSERT_INT_WITHIN(3, 20, x);
  TEST_ASSERT_INT_WITHIN(3, 20, y);
  TEST_ASSERT_TRUE(mapTouch(c, 3795, 255, x, y));
  TEST_ASSERT_INT_WITHIN(3, 300, x);
  TEST_ASSERT_INT_WITHIN(3, 220, y);
}

static void test_clamped_to_screen() {
  RawPoint raw[4] = {{400, 500}, {3600, 520}, {380, 3500}, {3620, 3480}};
  TouchCal c = computeTouchCal(raw);
  int x, y;
  TEST_ASSERT_TRUE(mapTouch(c, 0, 0, x, y));
  TEST_ASSERT_EQUAL(0, x);
  TEST_ASSERT_EQUAL(0, y);
  TEST_ASSERT_TRUE(mapTouch(c, 4095, 4095, x, y));
  TEST_ASSERT_EQUAL(319, x);
  TEST_ASSERT_EQUAL(239, y);
}

static void test_degenerate_rejected() {
  // All four taps at the same spot -> invalid calibration.
  RawPoint raw[4] = {{2000, 2000}, {2001, 2000}, {2000, 2001}, {2001, 2001}};
  TouchCal c = computeTouchCal(raw);
  TEST_ASSERT_FALSE(c.valid);
  int x, y;
  TEST_ASSERT_FALSE(mapTouch(c, 2000, 2000, x, y));
}

static void test_inconsistent_taps_rejected() {
  // Real readings from the first on-device run: TL and TR almost identical, BR near the centre.
  RawPoint raw[4] = {{608, 3500}, {512, 3627}, {3462, 3574}, {1375, 1395}};
  TEST_ASSERT_FALSE(computeTouchCal(raw).valid);
}

static void test_one_bad_corner_recovered() {
  // Real readings from the user's board: the TL corner of the panel is damaged and always
  // reads near the middle; the other three corners are consistent.
  RawPoint raw[4] = {{1485, 1428}, {3518, 625}, {434, 3658}, {3499, 3605}};
  TouchCal c = computeTouchCal(raw);
  TEST_ASSERT_TRUE(c.valid);
  TEST_ASSERT_EQUAL(0, c.badCorner);
  int x, y;
  TEST_ASSERT_TRUE(mapTouch(c, 3518, 625, x, y));  // TR
  TEST_ASSERT_INT_WITHIN(6, 300, x);
  TEST_ASSERT_INT_WITHIN(6, 20, y);
  TEST_ASSERT_TRUE(mapTouch(c, 434, 3658, x, y));  // BL
  TEST_ASSERT_INT_WITHIN(6, 20, x);
  TEST_ASSERT_INT_WITHIN(6, 220, y);
  TEST_ASSERT_TRUE(mapTouch(c, 3499, 3605, x, y));  // BR
  TEST_ASSERT_INT_WITHIN(6, 300, x);
  TEST_ASSERT_INT_WITHIN(6, 220, y);
}

static void test_good_corners_report_none() {
  RawPoint raw[4] = {{400, 500}, {3600, 520}, {380, 3500}, {3620, 3480}};
  TEST_ASSERT_EQUAL(-1, computeTouchCal(raw).badCorner);
}

static void test_opposite_directions_rejected() {
  // Top edge goes left->right with rising raw, bottom edge with falling raw: not a rectangle.
  RawPoint raw[4] = {{400, 500}, {3600, 500}, {3600, 3500}, {400, 3500}};
  TEST_ASSERT_FALSE(computeTouchCal(raw).valid);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_inconsistent_taps_rejected);
  RUN_TEST(test_one_bad_corner_recovered);
  RUN_TEST(test_good_corners_report_none);
  RUN_TEST(test_opposite_directions_rejected);
  RUN_TEST(test_straight_axes);
  RUN_TEST(test_swapped_and_inverted);
  RUN_TEST(test_clamped_to_screen);
  RUN_TEST(test_degenerate_rejected);
  return UNITY_END();
}
