#include "api.h"

#include <Arduino.h>
#include <ArduinoJson.h>

#include <functional>

#include "app_config.h"
#include "auth.h"
#include "parse.h"
#include "pkce.h"
#include "sys/https.h"

// All Web API paths and parameters live here (spec 6.2 + verified rules: search has no market,
// artist albums limit <= 10, playlist objects use "items").
namespace {
constexpr const char* kPlayer = "/v1/me/player";
constexpr const char* kPlaylistFields = "id,uri,name,images,owner(id),items(total)";
constexpr const char* kPlaylistItemFields =
    "total,offset,next,items(item(type,id,uri,name,duration_ms,artists(name),album(name,images),show(name),images))";
constexpr uint8_t kMaxAttempts = 5;

std::string enc(const std::string& s) { return sp::urlEncode(s); }
}  // namespace

class Api::Sink : public ResponseSink {
 public:
  explicit Sink(std::function<void(Stream&)> ok = nullptr) : ok_(std::move(ok)) {}
  std::string reason;
  int retryAfter = -1;
  void onBody(int status, Stream& body) override {
    if (status >= 200 && status < 300) {
      if (ok_) ok_(body);
      return;
    }
    JsonDocument doc;
    if (!deserializeJson(doc, body)) {
      sp::ApiErrorBody e;
      sp::fromJson(doc.as<JsonVariantConst>(), e);
      reason = e.reason;
      if (!e.message.empty()) Serial.printf("[api] HTTP %d: %s %s\n", status, e.message.c_str(), e.reason.c_str());
    }
  }

 private:
  std::function<void(Stream&)> ok_;
};

ApiResult Api::call(const char* method, const std::string& path, const std::string& body, Sink* sink) {
  sp::HttpOutcome o;
  o.isGet = strcmp(method, "GET") == 0;
  for (uint8_t attempt = 0; attempt < kMaxAttempts; ++attempt) {
    if (!auth_ensure_fresh(https_)) {
      ApiResult r;
      r.kind = auth_needs_relogin() ? sp::ErrorKind::NeedsRelogin : sp::ErrorKind::Network;
      return r;
    }
    if (!https_.begin(cfg::kApiHost)) {
      o.status = 0;
      o.reusedConnection = false;
    } else {
      Sink fallback;
      Sink* s = sink ? sink : &fallback;
      s->reason.clear();
      int retryAfter = -1;
      o.status = https_.request(method, path.c_str(), auth_bearer(), body.empty() ? nullptr : "application/json",
                                body.empty() ? nullptr : body.c_str(), s, &retryAfter);
      o.retryAfterS = retryAfter;
      o.reason = s->reason;
      o.reusedConnection = https_.reused();
    }
    sp::RetryDecision d = sp::decide(o);
    switch (d.action) {
      case sp::RetryDecision::Done: {
        ApiResult r;
        r.status = o.status;
        return r;
      }
      case sp::RetryDecision::RefreshThenRetry:
        o.alreadyRefreshed = true;
        if (!auth_ensure_fresh(https_, true)) {
          ApiResult r;
          r.kind = auth_needs_relogin() ? sp::ErrorKind::NeedsRelogin : sp::ErrorKind::Unauthorized;
          return r;
        }
        break;
      case sp::RetryDecision::Retry:
        if (d.delayMs) delay(d.delayMs);
        ++o.attempt;
        break;
      case sp::RetryDecision::Fail: {
        ApiResult r;
        r.kind = d.kind;
        r.delayMs = d.delayMs;
        r.status = o.status;
        return r;
      }
    }
  }
  ApiResult r;
  r.kind = sp::ErrorKind::Network;
  return r;
}

namespace {
template <typename T>
std::function<void(Stream&)> parser(T& out, JsonDocument filter) {
  return [&out, filter](Stream& body) mutable {
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, body, DeserializationOption::Filter(filter));
    if (err) Serial.printf("[api] JSON error: %s\n", err.c_str());
    else sp::fromJson(doc.as<JsonVariantConst>(), out);
  };
}

std::function<void(Stream&)> pageParser(sp::Page& out, sp::PageKind kind) {
  return [&out, kind](Stream& body) {
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, body, DeserializationOption::Filter(sp::pageFilter(kind)));
    if (err) Serial.printf("[api] JSON error: %s\n", err.c_str());
    else sp::fromJson(doc.as<JsonVariantConst>(), kind, out);
  };
}

std::function<void(Stream&)> detailParser(sp::DetailHeader& out, sp::ItemType type) {
  return [&out, type](Stream& body) {
    JsonDocument doc;
    if (!deserializeJson(doc, body, DeserializationOption::Filter(sp::detailFilter(type))))
      sp::fromJson(doc.as<JsonVariantConst>(), type, out);
  };
}
}  // namespace

ApiResult Api::getPlayback(sp::Playback& out) {
  out = sp::Playback{};
  Sink s(parser(out, sp::playbackFilter()));
  return call("GET", std::string(kPlayer) + "?additional_types=track,episode", "", &s);  // 204 leaves hasItem=false
}

ApiResult Api::getDevices(std::vector<sp::Device>& out) {
  out.clear();
  Sink s(parser(out, sp::devicesFilter()));
  return call("GET", std::string(kPlayer) + "/devices", "", &s);
}

ApiResult Api::play() { return call("PUT", std::string(kPlayer) + "/play", "", nullptr); }
ApiResult Api::pause() { return call("PUT", std::string(kPlayer) + "/pause", "", nullptr); }
ApiResult Api::next() { return call("POST", std::string(kPlayer) + "/next", "", nullptr); }
ApiResult Api::previous() { return call("POST", std::string(kPlayer) + "/previous", "", nullptr); }

ApiResult Api::seek(uint32_t ms) {
  return call("PUT", std::string(kPlayer) + "/seek?position_ms=" + std::to_string(ms), "", nullptr);
}

ApiResult Api::setVolume(uint8_t pct) {
  return call("PUT", std::string(kPlayer) + "/volume?volume_percent=" + std::to_string(pct > 100 ? 100 : pct), "",
              nullptr);
}

ApiResult Api::setShuffle(bool on) {
  return call("PUT", std::string(kPlayer) + "/shuffle?state=" + (on ? "true" : "false"), "", nullptr);
}

ApiResult Api::setRepeat(sp::RepeatMode mode) {
  return call("PUT", std::string(kPlayer) + "/repeat?state=" + sp::repeatParam(mode), "", nullptr);
}

ApiResult Api::isLiked(const std::string& uri, bool& out) {
  out = false;
  Sink s([&out](Stream& body) {
    JsonDocument doc;
    if (!deserializeJson(doc, body)) out = sp::containsFromJson(doc.as<JsonVariantConst>());
  });
  return call("GET", "/v1/me/library/contains?uris=" + enc(uri), "", &s);
}

ApiResult Api::setLiked(const std::string& uri, bool liked) {
  return call(liked ? "PUT" : "DELETE", "/v1/me/library?uris=" + enc(uri), "", nullptr);
}

ApiResult Api::myPlaylists(uint32_t offset, sp::Page& out) {
  out = sp::Page{};
  Sink s(pageParser(out, sp::PageKind::MyPlaylists));
  return call("GET", "/v1/me/playlists?limit=50&offset=" + std::to_string(offset), "", &s);
}

ApiResult Api::playlist(const std::string& id, sp::DetailHeader& out) {
  out = sp::DetailHeader{};
  Sink s(detailParser(out, sp::ItemType::Playlist));
  return call("GET", "/v1/playlists/" + id + "?fields=" + enc(kPlaylistFields), "", &s);
}

ApiResult Api::playlistItems(const std::string& id, uint32_t offset, sp::Page& out) {
  out = sp::Page{};
  Sink s(pageParser(out, sp::PageKind::PlaylistItems));
  return call("GET",
              "/v1/playlists/" + id + "/items?limit=50&additional_types=track&offset=" + std::to_string(offset) +
                  "&fields=" + enc(kPlaylistItemFields),
              "", &s);
}

ApiResult Api::savedTracks(uint32_t offset, sp::Page& out) {
  out = sp::Page{};
  Sink s(pageParser(out, sp::PageKind::SavedTracks));
  return call("GET", "/v1/me/tracks?limit=50&offset=" + std::to_string(offset), "", &s);
}

ApiResult Api::recentlyPlayed(sp::Page& out) {
  out = sp::Page{};
  Sink s(pageParser(out, sp::PageKind::RecentlyPlayed));
  return call("GET", std::string(kPlayer) + "/recently-played?limit=50", "", &s);
}

ApiResult Api::album(const std::string& id, sp::DetailHeader& out) {
  out = sp::DetailHeader{};
  Sink s(detailParser(out, sp::ItemType::Album));
  return call("GET", "/v1/albums/" + id, "", &s);
}

ApiResult Api::albumTracks(const std::string& id, uint32_t offset, sp::Page& out) {
  out = sp::Page{};
  Sink s(pageParser(out, sp::PageKind::AlbumTracks));
  return call("GET", "/v1/albums/" + id + "/tracks?limit=50&offset=" + std::to_string(offset), "", &s);
}

ApiResult Api::artist(const std::string& id, sp::DetailHeader& out) {
  out = sp::DetailHeader{};
  Sink s(detailParser(out, sp::ItemType::Artist));
  return call("GET", "/v1/artists/" + id, "", &s);
}

ApiResult Api::artistAlbums(const std::string& id, uint32_t offset, sp::Page& out) {
  out = sp::Page{};
  Sink s(pageParser(out, sp::PageKind::ArtistAlbums));
  return call("GET", "/v1/artists/" + id + "/albums?include_groups=album,single&limit=10&offset=" + std::to_string(offset),
              "", &s);
}

ApiResult Api::search(const std::string& q, sp::SearchResults& out) {
  out = sp::SearchResults{};
  Sink s(parser(out, sp::searchFilter()));
  return call("GET", "/v1/search?q=" + enc(q) + "&type=track,artist,album,playlist&limit=10", "", &s);
}

ApiResult Api::searchMore(const std::string& q, sp::ItemType type, uint32_t offset, sp::Page& out) {
  out = sp::Page{};
  const char* t = "track";
  sp::PageKind kind = sp::PageKind::SearchTracks;
  if (type == sp::ItemType::Artist) t = "artist", kind = sp::PageKind::SearchArtists;
  else if (type == sp::ItemType::Album) t = "album", kind = sp::PageKind::SearchAlbums;
  else if (type == sp::ItemType::Playlist) t = "playlist", kind = sp::PageKind::SearchPlaylists;
  Sink s(pageParser(out, kind));
  return call("GET", "/v1/search?q=" + enc(q) + "&type=" + t + "&limit=10&offset=" + std::to_string(offset), "", &s);
}

ApiResult Api::playContext(const std::string& contextUri, const std::string& offsetUri) {
  JsonDocument doc;
  doc["context_uri"] = contextUri;
  if (!offsetUri.empty() && contextUri.find(":artist:") == std::string::npos) doc["offset"]["uri"] = offsetUri;
  std::string body;
  serializeJson(doc, body);
  return call("PUT", std::string(kPlayer) + "/play", body, nullptr);
}

ApiResult Api::playUris(const std::vector<std::string>& uris) {
  JsonDocument doc;
  JsonArray a = doc["uris"].to<JsonArray>();
  for (const std::string& u : uris) a.add(u);
  std::string body;
  serializeJson(doc, body);
  return call("PUT", std::string(kPlayer) + "/play", body, nullptr);
}

ApiResult Api::queue(const std::string& uri) {
  return call("POST", std::string(kPlayer) + "/queue?uri=" + enc(uri), "", nullptr);
}

ApiResult Api::transfer(const std::string& deviceId) {
  JsonDocument doc;
  doc["device_ids"].to<JsonArray>().add(deviceId);
  doc["play"] = true;
  std::string body;
  serializeJson(doc, body);
  return call("PUT", kPlayer, body, nullptr);
}
