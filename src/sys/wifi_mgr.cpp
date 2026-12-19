#include "wifi_mgr.h"

#include <Arduino.h>
#include <WiFi.h>

#include <algorithm>
#include <ctime>

#include "app_config.h"
#include "storage.h"

#if __has_include("secrets.h")
#include "secrets.h"
#endif

namespace {
bool begun = false;
}

void wifi_begin() {
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.setAutoReconnect(true);
  std::string ssid = storage::getString(storage::kWifiSsid);
#ifdef WIFI_SSID
  if (ssid.empty()) {  // development convenience: seed from include/secrets.h
    storage::putString(storage::kWifiSsid, WIFI_SSID);
    storage::putString(storage::kWifiPass, WIFI_PASS);
    ssid = WIFI_SSID;
  }
#endif
  if (ssid.empty()) return;
  WiFi.begin(ssid.c_str(), storage::getString(storage::kWifiPass).c_str());
  begun = true;
}

WifiState wifi_state() {
  if (storage::getString(storage::kWifiSsid).empty() && !begun) return WifiState::NoConfig;
  switch (WiFi.status()) {
    case WL_CONNECTED:
      return WifiState::Connected;
    case WL_CONNECT_FAILED:
    case WL_NO_SSID_AVAIL:
      return WifiState::Failed;
    default:
      return WifiState::Connecting;
  }
}

bool wifi_connect(const std::string& ssid, const std::string& pass, uint32_t timeoutMs, std::string* error) {
  WiFi.disconnect(false, false);
  delay(100);
  WiFi.begin(ssid.c_str(), pass.c_str());
  begun = true;
  uint32_t start = millis();
  wl_status_t st = WiFi.status();
  while (millis() - start < timeoutMs) {
    st = WiFi.status();
    if (st == WL_CONNECTED || st == WL_CONNECT_FAILED || st == WL_NO_SSID_AVAIL) break;
    delay(100);
  }
  if (st == WL_CONNECTED) {
    storage::putString(storage::kWifiSsid, ssid);
    storage::putString(storage::kWifiPass, pass);
    return true;
  }
  if (error) {
    if (st == WL_NO_SSID_AVAIL) *error = "找不到這個網路";
    else if (st == WL_CONNECT_FAILED) *error = "密碼錯誤";
    else *error = "連線逾時";
  }
  // Fall back to the previously stored network, if any.
  std::string stored = storage::getString(storage::kWifiSsid);
  if (!stored.empty() && stored != ssid) WiFi.begin(stored.c_str(), storage::getString(storage::kWifiPass).c_str());
  return false;
}

std::vector<WifiNetwork> wifi_scan() {
  std::vector<WifiNetwork> out;
  int n = WiFi.scanNetworks(false, false);
  for (int i = 0; i < n; ++i) {
    std::string ssid = WiFi.SSID(i).c_str();
    if (ssid.empty()) continue;
    auto it = std::find_if(out.begin(), out.end(), [&](const WifiNetwork& w) { return w.ssid == ssid; });
    int rssi = WiFi.RSSI(i);
    bool secure = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
    if (it == out.end()) out.push_back({ssid, rssi, secure});
    else if (rssi > it->rssi) it->rssi = rssi;
  }
  WiFi.scanDelete();
  std::sort(out.begin(), out.end(), [](const WifiNetwork& a, const WifiNetwork& b) { return a.rssi > b.rssi; });
  return out;
}

void wifi_forget() {
  storage::remove(storage::kWifiSsid);
  storage::remove(storage::kWifiPass);
  WiFi.disconnect(false, true);
  begun = false;
}

std::string wifi_ssid() { return storage::getString(storage::kWifiSsid); }

int wifi_rssi() { return WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : 0; }

void wifi_start_time_sync() { configTzTime(cfg::kTimeZone, "pool.ntp.org", "time.google.com"); }

bool wifi_time_synced() { return time(nullptr) >= 1700000000; }
