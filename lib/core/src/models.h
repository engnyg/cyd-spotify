// Data models shared by the Spotify client, the backend and the UI (spec 6.1/6.2).
#pragma once

#include <cstdint>
#include <string>

namespace sp {

enum class RepeatMode : uint8_t { Off, Context, Track };
RepeatMode nextRepeat(RepeatMode m);
const char* repeatParam(RepeatMode m);

// Token endpoint response. refreshToken is empty when the response did not include one;
// error holds the OAuth error code ("invalid_grant", ...) when the request failed.
struct TokenResponse {
  std::string accessToken;
  std::string refreshToken;
  uint32_t expiresIn = 0;
  std::string error;
};

}  // namespace sp
