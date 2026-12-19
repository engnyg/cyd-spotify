#include "retry_policy.h"

#include <string>

namespace sp {

RetryDecision decide(const HttpOutcome& o) {
  RetryDecision d;
  if (o.status >= 200 && o.status < 300) return d;  // Done

  d.action = RetryDecision::Fail;
  if (o.status == 0) {
    d.kind = ErrorKind::Network;
    if (o.reusedConnection && o.attempt == 0) {  // stale keep-alive socket: reconnect once
      d.action = RetryDecision::Retry;
      d.kind = ErrorKind::None;
    }
    return d;
  }
  if (o.status == 401) {
    if (!o.alreadyRefreshed) {
      d.action = RetryDecision::RefreshThenRetry;
      return d;
    }
    d.kind = ErrorKind::Unauthorized;
    return d;
  }
  if (o.status == 429) {
    uint32_t waitMs = o.retryAfterS >= 0 ? uint32_t(o.retryAfterS) * 1000u : 1000u;
    if (o.reason == "QUOTA_EXCEEDED") {  // retrying won't help: pause for the full Retry-After
      d.kind = ErrorKind::QuotaExceeded;
      d.delayMs = waitMs;
      return d;
    }
    // Never wait inside the network task (it froze every control for up to 90 s): fail now and
    // let the caller pause polling for delayMs.
    if (waitMs > kRetryAfterCapMs) waitMs = kRetryAfterCapMs;
    d.delayMs = waitMs;
    d.kind = ErrorKind::RateLimited;
    return d;
  }
  if (o.status >= 500) {
    d.kind = ErrorKind::Server;
    if (o.isGet && o.attempt == 0) {
      d.action = RetryDecision::Retry;
      d.delayMs = 800;
      d.kind = ErrorKind::None;
    }
    return d;
  }
  if (o.status == 404) {
    d.kind = o.reason == "NO_ACTIVE_DEVICE" ? ErrorKind::NoActiveDevice : ErrorKind::NotFound;
    return d;
  }
  if (o.status == 403) {
    d.kind = o.reason == "PREMIUM_REQUIRED" ? ErrorKind::PremiumRequired : ErrorKind::Forbidden;
    return d;
  }
  d.kind = ErrorKind::Other;
  return d;
}

std::string errorToast(ErrorKind kind, uint32_t delayMs) {
  switch (kind) {
    case ErrorKind::NoActiveDevice:
      return "沒有播放中的裝置";
    case ErrorKind::PremiumRequired:
      return "這個操作需要 Premium";
    case ErrorKind::RateLimited:
    case ErrorKind::QuotaExceeded:
      return "Spotify 忙碌中，" + std::to_string((delayMs + 999) / 1000) + " 秒後再試";
    default:
      return "";
  }
}

}  // namespace sp
