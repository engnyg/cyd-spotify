// Spotify PKCE login state on the device (spec 6.3): token exchange, refresh with rotation, NVS.
#pragma once

#include <string>

#include "token_state.h"

class Https;

// Loads Client ID, refresh token and authorization time from NVS. True when a login exists.
bool auth_load();
// Exchanges the authorization code from the setup page. Saves the new login on success.
sp::TokenApply auth_exchange(Https& https, const std::string& code, const std::string& verifier);
// Refreshes the access token when it is about to expire (or when force is set).
// False when no valid token could be obtained; auth_needs_relogin() tells whether it is permanent.
bool auth_ensure_fresh(Https& https, bool force = false);
bool auth_needs_relogin();
bool auth_logged_in();
const char* auth_bearer();
void auth_logout();
const sp::TokenState& auth_state();
