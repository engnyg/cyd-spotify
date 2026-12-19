#include <unity.h>

#include "retry_policy.h"

using namespace sp;

void setUp() {}
void tearDown() {}

static HttpOutcome out(int status, int retryAfter = -1, const char* reason = "", bool isGet = true,
                       uint8_t attempt = 0) {
  HttpOutcome o;
  o.status = status;
  o.retryAfterS = retryAfter;
  o.reason = reason;
  o.isGet = isGet;
  o.attempt = attempt;
  return o;
}

static void test_2xx_done() {
  TEST_ASSERT_EQUAL(RetryDecision::Done, decide(out(200)).action);
  TEST_ASSERT_EQUAL(RetryDecision::Done, decide(out(204)).action);
}

static void test_401_refresh_once() {
  TEST_ASSERT_EQUAL(RetryDecision::RefreshThenRetry, decide(out(401)).action);
  HttpOutcome o = out(401);
  o.alreadyRefreshed = true;
  RetryDecision d = decide(o);
  TEST_ASSERT_EQUAL(RetryDecision::Fail, d.action);
  TEST_ASSERT_EQUAL(ErrorKind::Unauthorized, d.kind);
}

static void test_429_retry_after() {
  // No waiting inside the network task (it froze the UI for up to 90 s): fail at once and let
  // the backend pause polling for delayMs.
  RetryDecision d = decide(out(429, 5));
  TEST_ASSERT_EQUAL(RetryDecision::Fail, d.action);
  TEST_ASSERT_EQUAL(ErrorKind::RateLimited, d.kind);
  TEST_ASSERT_EQUAL_UINT32(5000, d.delayMs);
}

static void test_429_cap() { TEST_ASSERT_EQUAL_UINT32(30000, decide(out(429, 120)).delayMs); }

static void test_429_default() { TEST_ASSERT_EQUAL_UINT32(1000, decide(out(429)).delayMs); }

static void test_429_never_retries() {
  for (uint8_t attempt = 0; attempt < 4; ++attempt)
    TEST_ASSERT_EQUAL(RetryDecision::Fail, decide(out(429, 5, "", true, attempt)).action);
}

static void test_quota() {
  RetryDecision d = decide(out(429, 120, "QUOTA_EXCEEDED"));
  TEST_ASSERT_EQUAL(RetryDecision::Fail, d.action);
  TEST_ASSERT_EQUAL(ErrorKind::QuotaExceeded, d.kind);
  TEST_ASSERT_EQUAL_UINT32(120000, d.delayMs);
}

static void test_5xx_get_once() {
  RetryDecision d = decide(out(503, -1, "", true, 0));
  TEST_ASSERT_EQUAL(RetryDecision::Retry, d.action);
  TEST_ASSERT_EQUAL_UINT32(800, d.delayMs);
  d = decide(out(503, -1, "", true, 1));
  TEST_ASSERT_EQUAL(RetryDecision::Fail, d.action);
  TEST_ASSERT_EQUAL(ErrorKind::Server, d.kind);
  d = decide(out(503, -1, "", false, 0));
  TEST_ASSERT_EQUAL(RetryDecision::Fail, d.action);
  TEST_ASSERT_EQUAL(ErrorKind::Server, d.kind);
}

static void test_no_active_device() {
  RetryDecision d = decide(out(404, -1, "NO_ACTIVE_DEVICE", false));
  TEST_ASSERT_EQUAL(RetryDecision::Fail, d.action);
  TEST_ASSERT_EQUAL(ErrorKind::NoActiveDevice, d.kind);
  TEST_ASSERT_EQUAL(ErrorKind::NotFound, decide(out(404)).kind);
}

static void test_premium() {
  TEST_ASSERT_EQUAL(ErrorKind::PremiumRequired, decide(out(403, -1, "PREMIUM_REQUIRED", false)).kind);
  TEST_ASSERT_EQUAL(ErrorKind::Forbidden, decide(out(403)).kind);
}

static void test_stale_keepalive() {
  HttpOutcome o = out(0);
  o.reusedConnection = true;
  RetryDecision d = decide(o);
  TEST_ASSERT_EQUAL(RetryDecision::Retry, d.action);
  TEST_ASSERT_EQUAL_UINT32(0, d.delayMs);
  o.reusedConnection = false;
  d = decide(o);
  TEST_ASSERT_EQUAL(RetryDecision::Fail, d.action);
  TEST_ASSERT_EQUAL(ErrorKind::Network, d.kind);
}

static void test_toasts() {
  TEST_ASSERT_EQUAL_STRING("沒有播放中的裝置", errorToast(ErrorKind::NoActiveDevice, 0).c_str());
  TEST_ASSERT_EQUAL_STRING("這個操作需要 Premium", errorToast(ErrorKind::PremiumRequired, 0).c_str());
  TEST_ASSERT_EQUAL_STRING("Spotify 忙碌中，5 秒後再試", errorToast(ErrorKind::RateLimited, 5000).c_str());
  TEST_ASSERT_EQUAL_STRING("Spotify 忙碌中，5 秒後再試", errorToast(ErrorKind::QuotaExceeded, 5000).c_str());
  TEST_ASSERT_EQUAL_STRING("", errorToast(ErrorKind::None, 0).c_str());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_2xx_done);
  RUN_TEST(test_401_refresh_once);
  RUN_TEST(test_429_retry_after);
  RUN_TEST(test_429_cap);
  RUN_TEST(test_429_default);
  RUN_TEST(test_429_never_retries);
  RUN_TEST(test_quota);
  RUN_TEST(test_5xx_get_once);
  RUN_TEST(test_no_active_device);
  RUN_TEST(test_premium);
  RUN_TEST(test_stale_keepalive);
  RUN_TEST(test_toasts);
  return UNITY_END();
}
