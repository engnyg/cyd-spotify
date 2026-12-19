#include "auth.h"

#include <Arduino.h>
#include <ArduinoJson.h>

#include <ctime>

#include "app_config.h"
#include "parse.h"
#include "pkce.h"
#include "sys/https.h"
#include "sys/storage.h"

namespace {
sp::TokenState state;
std::string client_id;
bool needs_relogin = false;

class TokenSink : public ResponseSink {
 public:
  sp::TokenResponse resp;
  void onBody(int, Stream& body) override {
    JsonDocument doc;
    if (!deserializeJson(doc, body)) sp::fromJson(doc.as<JsonVariantConst>(), resp);
  }
};

int64_t now_s() { return int64_t(time(nullptr)); }

sp::TokenApply post_token(Https& https, const std::string& body, bool initial) {
  if (!https.begin(cfg::kAccountsHost)) return sp::TokenApply::TransientError;
  TokenSink sink;
  int status = https.request("POST", cfg::kTokenPath, nullptr, "application/x-www-form-urlencoded", body.c_str(), &sink);
  https.close();  // accounts.spotify.com is rarely used; free the TLS memory
  sp::TokenApply r = sp::applyTokenResponse(state, status, sink.resp, now_s(), initial);
  Serial.printf("[auth] token %s -> HTTP %d, %s\n", initial ? "exchange" : "refresh", status,
                r == sp::TokenApply::Ok ? "ok" : r == sp::TokenApply::NeedsRelogin ? "needs relogin" : "transient error");
  if (r == sp::TokenApply::Ok) {
    // Rotation: persist a new refresh token immediately (the old one stops working).
    storage::putString(storage::kRefreshTok, state.refreshToken);
    if (initial) storage::putU32(storage::kAuthAt, uint32_t(state.authorizedAt));
    needs_relogin = false;
  } else if (r == sp::TokenApply::NeedsRelogin) {
    needs_relogin = true;
  }
  return r;
}
}  // namespace

bool auth_load() {
  client_id = storage::getString(storage::kClientId);
  state = sp::TokenState{};
  state.refreshToken = storage::getString(storage::kRefreshTok);
  state.authorizedAt = storage::getU32(storage::kAuthAt);
  needs_relogin = false;
  Serial.printf("[auth] load: client_id %s, refresh token %u chars, authorized_at %lld\n",
                sp::isValidClientId(client_id) ? "ok" : "missing", (unsigned)state.refreshToken.size(),
                (long long)state.authorizedAt);
  return sp::isValidClientId(client_id) && !state.refreshToken.empty();
}

sp::TokenApply auth_exchange(Https& https, const std::string& code, const std::string& verifier) {
  client_id = storage::getString(storage::kClientId);
  return post_token(https, sp::buildTokenExchangeBody(client_id, code, verifier), true);
}

bool auth_ensure_fresh(Https& https, bool force) {
  if (state.refreshToken.empty() || needs_relogin) return false;
  if (!force && !state.accessToken.empty() && !sp::needsRefresh(state, now_s())) return true;
  return post_token(https, sp::buildRefreshBody(client_id, state.refreshToken), false) == sp::TokenApply::Ok;
}

bool auth_needs_relogin() { return needs_relogin; }

bool auth_logged_in() { return !state.refreshToken.empty() && !needs_relogin; }

const char* auth_bearer() { return state.accessToken.c_str(); }

void auth_logout() {
  storage::clearAuth();
  state = sp::TokenState{};
  needs_relogin = false;
}

const sp::TokenState& auth_state() { return state; }
