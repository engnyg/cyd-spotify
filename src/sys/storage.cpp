#include "storage.h"

#include <Preferences.h>

namespace storage {
namespace {
Preferences prefs;
bool opened = false;
}  // namespace

bool begin() {
  if (!opened) opened = prefs.begin("cyd", false);
  return opened;
}

std::string getString(const char* key, const char* def) {
  if (!begin() || !prefs.isKey(key)) return def;
  String v = prefs.getString(key, def);
  return std::string(v.c_str(), v.length());
}

bool putString(const char* key, const std::string& value) {
  return begin() && prefs.putString(key, value.c_str()) == value.size();
}

uint32_t getU32(const char* key, uint32_t def) {
  if (!begin() || !prefs.isKey(key)) return def;
  return prefs.getUInt(key, def);
}

bool putU32(const char* key, uint32_t value) { return begin() && prefs.putUInt(key, value) == sizeof(uint32_t); }

size_t getBlob(const char* key, void* out, size_t len) {
  if (!begin() || !prefs.isKey(key)) return 0;
  return prefs.getBytes(key, out, len);
}

bool putBlob(const char* key, const void* data, size_t len) { return begin() && prefs.putBytes(key, data, len) == len; }

bool remove(const char* key) { return begin() && prefs.remove(key); }

void clearAuth() {
  remove(kRefreshTok);
  remove(kAuthAt);
}

}  // namespace storage
