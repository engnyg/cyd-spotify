// Spotify Web API client (spec 6.2). One request at a time over the shared Https connection;
// retries, token refresh and back-off follow sp::decide().
#pragma once

#include <string>
#include <vector>

#include "models.h"
#include "retry_policy.h"

class Https;

struct ApiResult {
  sp::ErrorKind kind = sp::ErrorKind::None;
  uint32_t delayMs = 0;  // for RateLimited / QuotaExceeded: pause polling this long
  int status = 0;
  bool ok() const { return kind == sp::ErrorKind::None; }
};

class Api {
 public:
  explicit Api(Https& https) : https_(https) {}

  ApiResult getPlayback(sp::Playback& out);
  ApiResult getDevices(std::vector<sp::Device>& out);
  ApiResult play();
  ApiResult pause();
  ApiResult next();
  ApiResult previous();
  ApiResult seek(uint32_t ms);
  ApiResult setVolume(uint8_t pct);
  ApiResult setShuffle(bool on);
  ApiResult setRepeat(sp::RepeatMode mode);
  ApiResult isLiked(const std::string& uri, bool& out);
  ApiResult setLiked(const std::string& uri, bool liked);
  ApiResult myPlaylists(uint32_t offset, sp::Page& out);
  ApiResult playlist(const std::string& id, sp::DetailHeader& out);
  // 403/404 (e.g. Spotify editorial playlists) -> kind NotFound/Forbidden.
  ApiResult playlistItems(const std::string& id, uint32_t offset, sp::Page& out);
  ApiResult savedTracks(uint32_t offset, sp::Page& out);
  ApiResult recentlyPlayed(sp::Page& out);
  ApiResult album(const std::string& id, sp::DetailHeader& out);
  ApiResult albumTracks(const std::string& id, uint32_t offset, sp::Page& out);
  ApiResult artist(const std::string& id, sp::DetailHeader& out);
  ApiResult artistAlbums(const std::string& id, uint32_t offset, sp::Page& out);
  ApiResult search(const std::string& q, sp::SearchResults& out);
  ApiResult searchMore(const std::string& q, sp::ItemType type, uint32_t offset, sp::Page& out);
  ApiResult playContext(const std::string& contextUri, const std::string& offsetUri);
  ApiResult playUris(const std::vector<std::string>& uris);
  ApiResult queue(const std::string& uri);
  ApiResult transfer(const std::string& deviceId);

 private:
  class Sink;
  ApiResult call(const char* method, const std::string& path, const std::string& body, Sink* sink);
  Https& https_;
};
