// WiFi station management: stored network, on-screen picker support, SNTP (spec 6.3 step 1-2).
#pragma once

#include <string>
#include <vector>

enum class WifiState { NoConfig, Connecting, Connected, Failed };

struct WifiNetwork {
  std::string ssid;
  int rssi = 0;
  bool secure = false;
};

// Starts connecting to the network stored in NVS (dev builds seed it from include/secrets.h).
void wifi_begin();
WifiState wifi_state();
// Blocking: connect, and on success store the network in NVS. error gets a user-facing reason.
bool wifi_connect(const std::string& ssid, const std::string& pass, uint32_t timeoutMs, std::string* error);
// Blocking scan: unique SSIDs, strongest first.
std::vector<WifiNetwork> wifi_scan();
void wifi_forget();
std::string wifi_ssid();
int wifi_rssi();
// SNTP with the Taipei time zone; true once the clock is set.
void wifi_start_time_sync();
bool wifi_time_synced();
