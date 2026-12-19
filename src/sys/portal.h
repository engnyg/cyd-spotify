// Spotify login web page at http://cyd.local (spec 6.3 steps 3-9). Runs only while a login
// is needed; WiFi is chosen on the device screen.
#pragma once

#include <functional>
#include <string>

// Exchanges the authorization code. Returns "" on success or a user-facing error message.
using AuthCodeHandler = std::function<std::string(const std::string& code, const std::string& verifier)>;

void portal_start(AuthCodeHandler onCode);
void portal_stop();
// Call from the network task.
void portal_loop();
bool portal_active();
// "http://cyd.local" and the IP address form, for the on-screen QR/instructions.
std::string portal_url();
std::string portal_ip_url();
