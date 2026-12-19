// Single source of truth for constants (spec + plan Global Constraints).
// Pure C++: no Arduino includes, so native unit tests can use it too.
#pragma once

#include <cstdint>

namespace cfg {

inline constexpr const char* kFwVersion = "0.1.0";

// --- Spotify auth (spec 6.3) ---
inline constexpr const char* kRedirectUri = "http://127.0.0.1:8989/login";
inline constexpr const char* kAuthorizeUrl = "https://accounts.spotify.com/authorize";
inline constexpr const char* kAccountsHost = "accounts.spotify.com";
inline constexpr const char* kTokenPath = "/api/token";
inline constexpr const char* kApiHost = "api.spotify.com";
inline constexpr const char* kImageHost = "i.scdn.co";
inline constexpr const char* kScopes =
    "user-read-playback-state user-modify-playback-state user-read-currently-playing "
    "user-read-recently-played playlist-read-private playlist-read-collaborative "
    "user-library-read user-library-modify";

// Public 300px cover used by the Task 3 prototype.
inline constexpr const char* kDevCoverUrl = "https://i.scdn.co/image/ab67616d00001e02c3e9d7a6f66a31b4697d0a90";
inline constexpr const char* kDevThumbUrl = "https://i.scdn.co/image/ab67616d00004851c3e9d7a6f66a31b4697d0a90";

// Taipei time zone for all displayed dates.
inline constexpr const char* kTimeZone = "CST-8";
inline constexpr int64_t kTzOffsetSeconds = 8 * 3600;

}  // namespace cfg
