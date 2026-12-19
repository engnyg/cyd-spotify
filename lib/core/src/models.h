// Data models shared by the Spotify client, the backend and the UI (spec 6.1/6.2).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace sp {

enum class RepeatMode : uint8_t { Off, Context, Track };
RepeatMode nextRepeat(RepeatMode m);
const char* repeatParam(RepeatMode m);

enum class ItemType : uint8_t { Track, Episode, Album, Artist, Playlist, Unknown };
enum class DeviceType : uint8_t { Smartphone, Computer, Speaker, TV, Other };

// String caps in bytes (UTF-8 safe truncation, see utf8.h).
inline constexpr size_t kTitleMax = 160;
inline constexpr size_t kSubMax = 160;
inline constexpr size_t kUrlMax = 240;  // mosaic playlist images are ~190 chars
inline constexpr size_t kIdMax = 64;

// Token endpoint response. refreshToken is empty when the response did not include one;
// error holds the OAuth error code ("invalid_grant", ...) when the request failed.
struct TokenResponse {
  std::string accessToken;
  std::string refreshToken;
  uint32_t expiresIn = 0;
  std::string error;
};

struct Device {
  std::string id, name;
  DeviceType type = DeviceType::Other;
  bool isActive = false, isRestricted = false, supportsVolume = false;
  int8_t volumePercent = -1;  // -1 = unknown
};

struct Playback {
  bool hasItem = false;
  bool isPlaying = false;
  ItemType type = ItemType::Unknown;
  std::string itemId, itemUri, title;
  std::string subtitle;  // track: artists joined with "、"; episode: show name
  std::string album, coverUrl300, contextUri;
  uint32_t progressMs = 0, durationMs = 0;
  bool shuffle = false;
  RepeatMode repeat = RepeatMode::Off;
  Device device;
};

struct ListRow {
  ItemType type = ItemType::Unknown;
  std::string id, uri, title, subtitle, thumbUrl;
  uint32_t durationMs = 0;
};

struct Page {
  std::vector<ListRow> rows;
  uint32_t total = 0, offset = 0;
  bool hasNext = false;
};

struct SearchResults {
  Page tracks, artists, albums, playlists;
};

struct DetailHeader {
  ItemType type = ItemType::Unknown;
  std::string id, uri, title, subtitle, coverUrl;
  uint32_t total = 0;
  bool itemsReadable = true;
};

struct ApiErrorBody {
  int status = 0;
  std::string reason, message;
};

}  // namespace sp
