// Parse the URL the user pastes back after the Spotify login redirect (spec 6.3 step 4-5).
#pragma once

#include <string>

namespace sp {

struct CallbackResult {
  enum Status { Ok, MissingCode, StateMismatch, AuthError, Malformed } status = Malformed;
  std::string code;
  std::string error;
};

// Accepts a full URL, "?query", or a bare "a=b&c=d" query, with surrounding whitespace.
CallbackResult parseCallback(const std::string& pasted, const std::string& expectedState);

}  // namespace sp
