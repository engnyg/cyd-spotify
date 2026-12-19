#include <unity.h>

#include "timing_policy.h"

using namespace sp;

void setUp() {}
void tearDown() {}

static void test_power() {
  TEST_ASSERT_EQUAL(ScreenPower::On, screenPowerFor(999999, true));
  TEST_ASSERT_EQUAL(ScreenPower::On, screenPowerFor(179999, false));
  TEST_ASSERT_EQUAL(ScreenPower::Dimmed, screenPowerFor(180000, false));
  TEST_ASSERT_EQUAL(ScreenPower::Dimmed, screenPowerFor(599999, false));
  TEST_ASSERT_EQUAL(ScreenPower::Off, screenPowerFor(600000, false));
}

static void test_poll() {
  TEST_ASSERT_EQUAL_UINT32(3000, pollIntervalMs(ScreenPower::On, true));
  TEST_ASSERT_EQUAL_UINT32(5000, pollIntervalMs(ScreenPower::On, false));
  TEST_ASSERT_EQUAL_UINT32(15000, pollIntervalMs(ScreenPower::Dimmed, false));
  TEST_ASSERT_EQUAL_UINT32(60000, pollIntervalMs(ScreenPower::Off, false));
}

static void test_time_reached_wraps() {
  TEST_ASSERT_TRUE(timeReached(1000, 1000));
  TEST_ASSERT_FALSE(timeReached(999, 1000));
  // millis() wraps after 49.7 days: a deadline just past the wrap must still be "later".
  TEST_ASSERT_FALSE(timeReached(0xFFFFFF00u, 0x00000100u));
  TEST_ASSERT_TRUE(timeReached(0x00000200u, 0xFFFFFF00u));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_power);
  RUN_TEST(test_poll);
  RUN_TEST(test_time_reached_wraps);
  return UNITY_END();
}
