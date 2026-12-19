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

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_power);
  RUN_TEST(test_poll);
  return UNITY_END();
}
