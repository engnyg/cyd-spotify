#include "token_state.h"

#include <cstdio>

namespace sp {

bool needsRefresh(const TokenState& s, int64_t now) { return now >= s.accessExpiresAt - kRefreshMarginS; }

TokenApply applyTokenResponse(TokenState& s, int httpStatus, const TokenResponse& r, int64_t now,
                              bool isInitialExchange) {
  if (httpStatus >= 200 && httpStatus < 300 && !r.accessToken.empty()) {
    s.accessToken = r.accessToken;
    if (!r.refreshToken.empty()) s.refreshToken = r.refreshToken;
    s.accessExpiresAt = now + r.expiresIn;
    if (isInitialExchange) s.authorizedAt = now;
    return TokenApply::Ok;
  }
  if (r.error == "invalid_grant") return TokenApply::NeedsRelogin;
  return TokenApply::TransientError;
}

int64_t loginExpiresAt(const TokenState& s) { return s.authorizedAt + kRefreshTokenLifetimeS; }

bool loginExpiryWarning(const TokenState& s, int64_t now) { return now >= loginExpiresAt(s) - kExpiryWarningS; }

std::string formatDateTaipei(int64_t epoch) {
  // Civil-from-days (Howard Hinnant), on the Taipei local day.
  int64_t days = (epoch + 8 * 3600) / 86400;
  if ((epoch + 8 * 3600) % 86400 < 0) --days;
  days += 719468;
  int64_t era = (days >= 0 ? days : days - 146096) / 146097;
  int64_t doe = days - era * 146097;
  int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  int64_t y = yoe + era * 400;
  int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  int64_t mp = (5 * doy + 2) / 153;
  int64_t d = doy - (153 * mp + 2) / 5 + 1;
  int64_t m = mp < 10 ? mp + 3 : mp - 9;
  if (m <= 2) ++y;
  char buf[16];
  std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d", int(y), int(m), int(d));
  return buf;
}

}  // namespace sp
