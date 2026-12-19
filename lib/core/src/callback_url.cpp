#include "callback_url.h"

#include "pkce.h"

namespace sp {
namespace {

std::string trim(const std::string& s) {
  size_t b = 0, e = s.size();
  while (b < e && (s[b] == ' ' || s[b] == '\t' || s[b] == '\r' || s[b] == '\n')) ++b;
  while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\r' || s[e - 1] == '\n')) --e;
  return s.substr(b, e - b);
}

// Returns the decoded value of `key` in an a=b&c=d query, or false if absent.
bool queryParam(const std::string& query, const std::string& key, std::string& out) {
  size_t pos = 0;
  while (pos <= query.size()) {
    size_t amp = query.find('&', pos);
    if (amp == std::string::npos) amp = query.size();
    std::string pair = query.substr(pos, amp - pos);
    size_t eq = pair.find('=');
    if (eq != std::string::npos && pair.substr(0, eq) == key) {
      out = urlDecode(pair.substr(eq + 1));
      return true;
    }
    pos = amp + 1;
  }
  return false;
}

}  // namespace

CallbackResult parseCallback(const std::string& pasted, const std::string& expectedState) {
  CallbackResult r;
  std::string s = trim(pasted);
  size_t hash = s.find('#');
  if (hash != std::string::npos) s = s.substr(0, hash);
  size_t q = s.find('?');
  std::string query = (q != std::string::npos) ? s.substr(q + 1) : s;
  if (query.find('=') == std::string::npos) {
    r.status = CallbackResult::Malformed;
    return r;
  }

  std::string state, code, error;
  bool hasState = queryParam(query, "state", state);
  bool hasCode = queryParam(query, "code", code);
  bool hasError = queryParam(query, "error", error);
  if (!hasState && !hasCode && !hasError) {
    r.status = CallbackResult::Malformed;
    return r;
  }
  if (!hasState || state != expectedState) {
    r.status = CallbackResult::StateMismatch;
    return r;
  }
  if (hasError) {
    r.status = CallbackResult::AuthError;
    r.error = error;
    return r;
  }
  if (!hasCode || code.empty()) {
    r.status = CallbackResult::MissingCode;
    return r;
  }
  r.status = CallbackResult::Ok;
  r.code = code;
  return r;
}

}  // namespace sp
