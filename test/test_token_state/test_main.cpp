#include <unity.h>

#include "token_state.h"

using namespace sp;

void setUp() {}
void tearDown() {}

static TokenResponse ok(const char* access, const char* refresh, uint32_t expiresIn) {
  TokenResponse r;
  r.accessToken = access;
  r.refreshToken = refresh;
  r.expiresIn = expiresIn;
  return r;
}

static void test_needs_refresh_margin() {
  TokenState s;
  s.accessExpiresAt = 1000;
  TEST_ASSERT_FALSE(needsRefresh(s, 909));
  TEST_ASSERT_TRUE(needsRefresh(s, 910));
}

static void test_rotation_replaces() {
  TokenState s;
  s.refreshToken = "old";
  TEST_ASSERT_EQUAL(TokenApply::Ok, applyTokenResponse(s, 200, ok("a", "new", 3600), 100, false));
  TEST_ASSERT_EQUAL_STRING("new", s.refreshToken.c_str());
  TEST_ASSERT_EQUAL_STRING("a", s.accessToken.c_str());
}

static void test_rotation_absent_keeps() {
  TokenState s;
  s.refreshToken = "old";
  TEST_ASSERT_EQUAL(TokenApply::Ok, applyTokenResponse(s, 200, ok("a", "", 3600), 100, false));
  TEST_ASSERT_EQUAL_STRING("old", s.refreshToken.c_str());
}

static void test_expires_at() {
  TokenState s;
  applyTokenResponse(s, 200, ok("a", "r", 3600), 100, false);
  TEST_ASSERT_EQUAL_INT64(3700, s.accessExpiresAt);
}

static void test_initial_sets_authorized_at() {
  TokenState s;
  applyTokenResponse(s, 200, ok("a", "r", 3600), 500, true);
  TEST_ASSERT_EQUAL_INT64(500, s.authorizedAt);
  applyTokenResponse(s, 200, ok("b", "r2", 3600), 9000, false);
  TEST_ASSERT_EQUAL_INT64(500, s.authorizedAt);
}

static void test_invalid_grant() {
  TokenState s;
  s.refreshToken = "old";
  TokenResponse r;
  r.error = "invalid_grant";
  TEST_ASSERT_EQUAL(TokenApply::NeedsRelogin, applyTokenResponse(s, 400, r, 100, false));
}

static void test_token_5xx() {
  TokenState s;
  s.accessToken = "keep";
  s.refreshToken = "old";
  s.accessExpiresAt = 42;
  TEST_ASSERT_EQUAL(TokenApply::TransientError, applyTokenResponse(s, 503, TokenResponse{}, 100, false));
  TEST_ASSERT_EQUAL(TokenApply::TransientError, applyTokenResponse(s, 0, TokenResponse{}, 100, false));
  TEST_ASSERT_EQUAL_STRING("keep", s.accessToken.c_str());
  TEST_ASSERT_EQUAL_STRING("old", s.refreshToken.c_str());
  TEST_ASSERT_EQUAL_INT64(42, s.accessExpiresAt);
}

static void test_login_expiry() {
  TokenState s;
  s.authorizedAt = 0;
  TEST_ASSERT_EQUAL_INT64(15552000, loginExpiresAt(s));
  TEST_ASSERT_FALSE(loginExpiryWarning(s, 14342399));
  TEST_ASSERT_TRUE(loginExpiryWarning(s, 14342400));
}

static void test_format_date() {
  TEST_ASSERT_EQUAL_STRING("2026-12-19", formatDateTaipei(1797638400).c_str());  // 08:00 Taipei
  TEST_ASSERT_EQUAL_STRING("2026-12-18", formatDateTaipei(1797609599).c_str());  // 23:59:59 the day before
  TEST_ASSERT_EQUAL_STRING("2026-12-19", formatDateTaipei(1797609600).c_str());  // midnight
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_needs_refresh_margin);
  RUN_TEST(test_rotation_replaces);
  RUN_TEST(test_rotation_absent_keeps);
  RUN_TEST(test_expires_at);
  RUN_TEST(test_initial_sets_authorized_at);
  RUN_TEST(test_invalid_grant);
  RUN_TEST(test_token_5xx);
  RUN_TEST(test_login_expiry);
  RUN_TEST(test_format_date);
  return UNITY_END();
}
