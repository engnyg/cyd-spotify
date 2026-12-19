// What to do after each Web API response (spec 3.2, plan Task 5).
#pragma once

#include <cstdint>
#include <string>

namespace sp {

enum class ErrorKind {
  None,
  NoActiveDevice,
  PremiumRequired,
  RateLimited,
  QuotaExceeded,
  Unauthorized,
  NotFound,
  Forbidden,
  Server,
  Network,
  NeedsRelogin,
  Other
};

struct HttpOutcome {
  int status = 0;  // 0 = transport error (no HTTP response)
  int retryAfterS = -1;
  std::string reason;  // error.reason from the body, if any
  bool isGet = true;
  bool reusedConnection = false;
  uint8_t attempt = 0;  // 0 for the first try
  bool alreadyRefreshed = false;
};

struct RetryDecision {
  enum Action { Done, RefreshThenRetry, Retry, Fail } action = Done;
  uint32_t delayMs = 0;
  ErrorKind kind = ErrorKind::None;
};

inline constexpr uint32_t kRetryAfterCapMs = 30000;
inline constexpr uint8_t kMaxRateLimitAttempts = 3;

RetryDecision decide(const HttpOutcome& o);
// Toast text for an error (Global Constraints copy); empty when nothing should be shown.
std::string errorToast(ErrorKind kind, uint32_t delayMs);

}  // namespace sp
