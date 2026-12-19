#include <unity.h>

#include "syllable.h"

using namespace zy;

void setUp() {}
void tearDown() {}

static void test_compose_tone1() {
  Composer c;
  TEST_ASSERT_FALSE(c.press(U'ㄓ'));
  TEST_ASSERT_FALSE(c.press(U'ㄡ'));
  TEST_ASSERT_TRUE(c.pressSpace());
  TEST_ASSERT_EQUAL_UINT16(packSyllable(15, 0, 8, 1), c.take());
  TEST_ASSERT_TRUE(c.empty());
}

static void test_compose_tone2() {
  Composer c;
  TEST_ASSERT_FALSE(c.press(U'ㄐ'));
  TEST_ASSERT_FALSE(c.press(U'ㄧ'));
  TEST_ASSERT_FALSE(c.press(U'ㄝ'));
  TEST_ASSERT_TRUE(c.press(U'ˊ'));
  TEST_ASSERT_EQUAL_UINT16(packSyllable(12, 1, 4, 2), c.take());
}

static void test_replace_same_slot() {
  Composer c;
  c.press(U'ㄓ');
  c.press(U'ㄗ');
  TEST_ASSERT_EQUAL_STRING("ㄗ", c.display().c_str());
}

static void test_order_free() {
  Composer c;
  c.press(U'ㄡ');
  c.press(U'ㄓ');
  TEST_ASSERT_EQUAL_STRING("ㄓㄡ", c.display().c_str());
}

static void test_tone_without_symbol() {
  Composer c;
  TEST_ASSERT_FALSE(c.press(U'ˊ'));
  TEST_ASSERT_TRUE(c.empty());
  TEST_ASSERT_EQUAL_STRING("", c.display().c_str());
}

static void test_space_empty() {
  Composer c;
  TEST_ASSERT_FALSE(c.pressSpace());
}

static void test_backspace() {
  Composer c;
  c.press(U'ㄐ');
  c.press(U'ㄧ');
  TEST_ASSERT_TRUE(c.backspace());
  TEST_ASSERT_EQUAL_STRING("ㄐ", c.display().c_str());
  TEST_ASSERT_TRUE(c.backspace());
  TEST_ASSERT_TRUE(c.empty());
  TEST_ASSERT_FALSE(c.backspace());
}

static void test_backspace_removes_last_pressed() {
  Composer c;
  c.press(U'ㄡ');  // final first
  c.press(U'ㄓ');  // initial second
  TEST_ASSERT_TRUE(c.backspace());
  TEST_ASSERT_EQUAL_STRING("ㄡ", c.display().c_str());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_compose_tone1);
  RUN_TEST(test_compose_tone2);
  RUN_TEST(test_replace_same_slot);
  RUN_TEST(test_order_free);
  RUN_TEST(test_tone_without_symbol);
  RUN_TEST(test_space_empty);
  RUN_TEST(test_backspace);
  RUN_TEST(test_backspace_removes_last_pressed);
  return UNITY_END();
}
