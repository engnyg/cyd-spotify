#include <unity.h>

#include "callback_url.h"

using namespace sp;

void setUp() {}
void tearDown() {}

static void test_callback_full_url() {
  auto r = parseCallback("http://127.0.0.1:8989/login?code=AQB1&state=s1", "s1");
  TEST_ASSERT_EQUAL(CallbackResult::Ok, r.status);
  TEST_ASSERT_EQUAL_STRING("AQB1", r.code.c_str());
}

static void test_callback_query_only() {
  TEST_ASSERT_EQUAL(CallbackResult::Ok, parseCallback("?code=AQB1&state=s1", "s1").status);
  auto r = parseCallback("code=AQB1&state=s1", "s1");
  TEST_ASSERT_EQUAL(CallbackResult::Ok, r.status);
  TEST_ASSERT_EQUAL_STRING("AQB1", r.code.c_str());
}

static void test_callback_whitespace() {
  auto r = parseCallback("  \thttp://127.0.0.1:8989/login?code=AQB1&state=s1\r\n ", "s1");
  TEST_ASSERT_EQUAL(CallbackResult::Ok, r.status);
  TEST_ASSERT_EQUAL_STRING("AQB1", r.code.c_str());
}

static void test_callback_encoded() {
  auto r = parseCallback("code=AQ%2DB&state=s1", "s1");
  TEST_ASSERT_EQUAL(CallbackResult::Ok, r.status);
  TEST_ASSERT_EQUAL_STRING("AQ-B", r.code.c_str());
}

static void test_callback_fragment_ignored() {
  auto r = parseCallback("http://127.0.0.1:8989/login?code=AQB1&state=s1#_", "s1");
  TEST_ASSERT_EQUAL(CallbackResult::Ok, r.status);
  TEST_ASSERT_EQUAL_STRING("AQB1", r.code.c_str());
}

static void test_callback_state_mismatch() {
  TEST_ASSERT_EQUAL(CallbackResult::StateMismatch, parseCallback("?code=AQB1&state=s2", "s1").status);
}

static void test_callback_error() {
  auto r = parseCallback("?error=access_denied&state=s1", "s1");
  TEST_ASSERT_EQUAL(CallbackResult::AuthError, r.status);
  TEST_ASSERT_EQUAL_STRING("access_denied", r.error.c_str());
}

static void test_callback_missing_code() {
  TEST_ASSERT_EQUAL(CallbackResult::MissingCode, parseCallback("?state=s1", "s1").status);
}

static void test_callback_garbage() {
  TEST_ASSERT_EQUAL(CallbackResult::Malformed, parseCallback("hello", "s1").status);
  TEST_ASSERT_EQUAL(CallbackResult::Malformed, parseCallback("", "s1").status);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_callback_full_url);
  RUN_TEST(test_callback_query_only);
  RUN_TEST(test_callback_whitespace);
  RUN_TEST(test_callback_encoded);
  RUN_TEST(test_callback_fragment_ignored);
  RUN_TEST(test_callback_state_mismatch);
  RUN_TEST(test_callback_error);
  RUN_TEST(test_callback_missing_code);
  RUN_TEST(test_callback_garbage);
  return UNITY_END();
}
