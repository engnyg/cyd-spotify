// PKCE (RFC 7636, S256) and OAuth request builders for Spotify (spec 6.3).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace sp {

void sha256(const uint8_t* data, size_t len, uint8_t out[32]);
// Base64url without '=' padding.
std::string base64url(const uint8_t* data, size_t len);
// Percent-encodes everything except unreserved characters (A-Z a-z 0-9 - . _ ~).
std::string urlEncode(const std::string& s);
// Decodes %XX and '+' (as space).
std::string urlDecode(const std::string& s);

// 43-character verifier from 32 random bytes.
std::string makeCodeVerifier(const uint8_t random32[32]);
std::string codeChallengeS256(const std::string& verifier);

std::string buildAuthorizeUrl(const std::string& clientId, const std::string& challenge, const std::string& state);
std::string buildTokenExchangeBody(const std::string& clientId, const std::string& code, const std::string& verifier);
std::string buildRefreshBody(const std::string& clientId, const std::string& refreshToken);

// Exactly 32 hex digits (either case).
bool isValidClientId(const std::string& s);

}  // namespace sp
