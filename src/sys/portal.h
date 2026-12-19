// Spotify login web page at http://cyd.local (spec 6.3 steps 3-9). Runs only while a login
// is needed; WiFi is chosen on the device screen.
#pragma once

#include <functional>
#include <string>

// Receives the authorization code from the pasted URL. Runs inside the HTTP request, so it must
// only store the code: the TLS token exchange needs the memory the request is holding.
using AuthCodeHandler = std::function<void(const std::string& code, const std::string& verifier)>;

void portal_start(AuthCodeHandler onCode);
void portal_stop();
// Call from the network task.
void portal_loop();
bool portal_active();
// Message shown at the top of the page (e.g. the result of the deferred token exchange).
void portal_set_status(const std::string& message, bool isError);
// "http://cyd.local" and the IP address form, for the on-screen QR/instructions.
std::string portal_url();
std::string portal_ip_url();
