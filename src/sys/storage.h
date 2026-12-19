// Thin NVS wrapper (Preferences namespace "cyd"). Spec 6.9.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace storage {

// NVS keys.
inline constexpr const char* kWifiSsid = "wifi_ssid";
inline constexpr const char* kWifiPass = "wifi_pass";
inline constexpr const char* kClientId = "client_id";
inline constexpr const char* kRefreshTok = "refresh_tok";
inline constexpr const char* kAuthAt = "auth_at";
inline constexpr const char* kTouchCal = "touch_cal5";  // v5 (TouchCal.badCorner): own XPT2046 driver, MADCTL 0x20, alignment check
inline constexpr const char* kBrightness = "brightness";

bool begin();
std::string getString(const char* key, const char* def = "");
bool putString(const char* key, const std::string& value);
uint32_t getU32(const char* key, uint32_t def = 0);
bool putU32(const char* key, uint32_t value);
size_t getBlob(const char* key, void* out, size_t len);
bool putBlob(const char* key, const void* data, size_t len);
bool remove(const char* key);
// Forget the Spotify login (refresh token + authorization time). Keeps WiFi/Client ID.
void clearAuth();

}  // namespace storage
