#include <unity.h>

#include "models.h"
#include "playback_clock.h"

using namespace sp;

void setUp() {}
void tearDown() {}

static void test_clock_advances() {
  PlaybackClock c;
  c.sync(10000, 200000, true, 1000);
  TEST_ASSERT_EQUAL_UINT32(13000, c.positionAt(4000));
}

static void test_clock_paused() {
  PlaybackClock c;
  c.sync(10000, 200000, false, 1000);
  TEST_ASSERT_EQUAL_UINT32(10000, c.positionAt(9000));
  c.sync(10000, 200000, true, 1000);
  c.setPlaying(false, 3000);  // paused at 12000
  TEST_ASSERT_EQUAL_UINT32(12000, c.positionAt(9000));
}

static void test_clock_clamps() {
  PlaybackClock c;
  c.sync(199000, 200000, true, 0);
  TEST_ASSERT_EQUAL_UINT32(200000, c.positionAt(5000));
}

static void test_seek_local() {
  PlaybackClock c;
  c.sync(10000, 200000, true, 1000);
  c.seekLocal(50000, 2000);
  TEST_ASSERT_EQUAL_UINT32(51000, c.positionAt(3000));
}

static void test_repeat_cycle() {
  TEST_ASSERT_EQUAL(RepeatMode::Context, nextRepeat(RepeatMode::Off));
  TEST_ASSERT_EQUAL(RepeatMode::Track, nextRepeat(RepeatMode::Context));
  TEST_ASSERT_EQUAL(RepeatMode::Off, nextRepeat(RepeatMode::Track));
  TEST_ASSERT_EQUAL_STRING("off", repeatParam(RepeatMode::Off));
  TEST_ASSERT_EQUAL_STRING("context", repeatParam(RepeatMode::Context));
  TEST_ASSERT_EQUAL_STRING("track", repeatParam(RepeatMode::Track));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_clock_advances);
  RUN_TEST(test_clock_paused);
  RUN_TEST(test_clock_clamps);
  RUN_TEST(test_seek_local);
  RUN_TEST(test_repeat_cycle);
  return UNITY_END();
}
