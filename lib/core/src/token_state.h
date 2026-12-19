// Access/refresh token lifecycle rules (spec 3.2, 6.3).
#pragma once

#include <cstdint>
#include <string>

#include "models.h"

namespace sp {

struct TokenState {
  std::string accessToken, refreshToken;
  int64_t accessExpiresAt = 0;  // epoch seconds
  int64_t authorizedAt = 0;     // epoch seconds of the user's login (refresh token lifetime starts here)
};

inline constexpr int64_t kRefreshMarginS = 90;
inline constexpr int64_t kRefreshTokenLifetimeS = 180LL * 86400;
inline constexpr int64_t kExpiryWarningS = 14LL * 86400;

bool needsRefresh(const TokenState& s, int64_t now);

enum class TokenApply { Ok, NeedsRelogin, TransientError };
// Applies a token endpoint response. Rotation: a new refresh token replaces the old one;
// an absent one keeps it. invalid_grant -> NeedsRelogin; network/5xx -> TransientError (state untouched).
TokenApply applyTokenResponse(TokenState& s, int httpStatus, const TokenResponse& r, int64_t now,
                              bool isInitialExchange);

int64_t loginExpiresAt(const TokenState& s);
bool loginExpiryWarning(const TokenState& s, int64_t now);
// "YYYY-MM-DD" in Taipei time (UTC+8).
std::string formatDateTaipei(int64_t epoch);

}  // namespace sp
