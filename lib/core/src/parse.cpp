#include "parse.h"

#include <cstring>

#include "utf8.h"

namespace sp {
namespace {

std::string str(JsonVariantConst v, size_t cap) {
  const char* s = v.as<const char*>();
  std::string out = s ? s : "";
  truncate_utf8(out, cap);
  return out;
}

// Images are [{url,width,...}] sorted large -> small. Pick the one closest to `want` px.
std::string pickImage(JsonVariantConst images, int want) {
  std::string best;
  int bestDiff = 1 << 30;
  for (JsonVariantConst img : images.as<JsonArrayConst>()) {
    int w = img["width"] | 0;
    int diff = w ? (w > want ? w - want : want - w) : (1 << 29);
    if (diff < bestDiff) {
      bestDiff = diff;
      best = str(img["url"], kUrlMax);
    }
  }
  return best;
}

std::string smallestImage(JsonVariantConst images) { return pickImage(images, 0); }

std::string joinArtists(JsonVariantConst artists) {
  std::string out;
  for (JsonVariantConst a : artists.as<JsonArrayConst>()) {
    const char* n = a["name"];
    if (!n) continue;
    if (!out.empty()) out += "、";
    out += n;
  }
  truncate_utf8(out, kSubMax);
  return out;
}

ItemType itemType(const char* t) {
  if (!t) return ItemType::Unknown;
  if (!strcmp(t, "track")) return ItemType::Track;
  if (!strcmp(t, "episode")) return ItemType::Episode;
  if (!strcmp(t, "album")) return ItemType::Album;
  if (!strcmp(t, "artist")) return ItemType::Artist;
  if (!strcmp(t, "playlist")) return ItemType::Playlist;
  return ItemType::Unknown;
}

DeviceType deviceType(const char* t) {
  if (!t) return DeviceType::Other;
  if (!strcmp(t, "Smartphone")) return DeviceType::Smartphone;
  if (!strcmp(t, "Computer")) return DeviceType::Computer;
  if (!strcmp(t, "Speaker") || !strcmp(t, "AVR") || !strcmp(t, "CastAudio")) return DeviceType::Speaker;
  if (!strcmp(t, "TV") || !strcmp(t, "STB") || !strcmp(t, "CastVideo")) return DeviceType::TV;
  return DeviceType::Other;
}

void parseDevice(JsonVariantConst d, Device& out) {
  out.id = str(d["id"], kIdMax * 2);
  out.name = str(d["name"], kTitleMax);
  out.type = deviceType(d["type"]);
  out.isActive = d["is_active"] | false;
  out.isRestricted = d["is_restricted"] | false;
  out.supportsVolume = d["supports_volume"] | false;
  out.volumePercent = d["volume_percent"].is<int>() ? int8_t(d["volume_percent"].as<int>()) : int8_t(-1);
}

// ---- filters ----
// Child nodes must be created explicitly: a proxy to a missing member converts to a null
// variant, and writes through it are dropped.
JsonObject child(JsonObject parent, const char* key) { return parent[key].to<JsonObject>(); }
JsonObject firstOf(JsonObject parent, const char* key) { return parent[key].to<JsonArray>().add<JsonObject>(); }

void imageFilter(JsonObject parent, const char* key) {
  JsonObject img = firstOf(parent, key);
  img["url"] = true;
  img["width"] = true;
}

void trackFilter(JsonObject f, bool withAlbum) {
  f["type"] = true;
  f["id"] = true;
  f["uri"] = true;
  f["name"] = true;
  f["duration_ms"] = true;
  firstOf(f, "artists")["name"] = true;
  child(f, "show")["name"] = true;
  imageFilter(f, "images");
  if (withAlbum) {
    JsonObject album = child(f, "album");
    album["name"] = true;
    imageFilter(album, "images");
  }
}

void collectionFilter(JsonObject f) {  // album / playlist / artist rows
  f["type"] = true;
  f["id"] = true;
  f["uri"] = true;
  f["name"] = true;
  child(f, "owner")["id"] = true;
  child(f, "items")["total"] = true;
  f["total_tracks"] = true;
  f["album_type"] = true;
  firstOf(f, "artists")["name"] = true;
  imageFilter(f, "images");
}

void pagingFilter(JsonObject f) {
  f["total"] = true;
  f["offset"] = true;
  f["next"] = true;
}

// ---- row builders ----
ListRow trackRow(JsonVariantConst t, bool withAlbum) {
  ListRow r;
  r.type = itemType(t["type"]);
  if (r.type == ItemType::Unknown) r.type = ItemType::Track;
  r.id = str(t["id"], kIdMax);
  r.uri = str(t["uri"], kIdMax + 24);
  r.title = str(t["name"], kTitleMax);
  r.durationMs = t["duration_ms"] | 0u;
  if (r.type == ItemType::Episode) {
    r.subtitle = str(t["show"]["name"], kSubMax);
    r.thumbUrl = smallestImage(t["images"]);
  } else {
    r.subtitle = joinArtists(t["artists"]);
    if (withAlbum && t["album"]["name"].is<const char*>()) {
      r.subtitle += " · ";
      r.subtitle += t["album"]["name"].as<const char*>();
      truncate_utf8(r.subtitle, kSubMax);
    }
    if (withAlbum) r.thumbUrl = smallestImage(t["album"]["images"]);
  }
  return r;
}

ListRow collectionRow(JsonVariantConst c, ItemType fallback) {
  ListRow r;
  r.type = itemType(c["type"]);
  if (r.type == ItemType::Unknown) r.type = fallback;
  r.id = str(c["id"], kIdMax);
  r.uri = str(c["uri"], kIdMax + 24);
  r.title = str(c["name"], kTitleMax);
  r.thumbUrl = smallestImage(c["images"]);
  switch (r.type) {
    case ItemType::Playlist: {
      const char* owner = c["owner"]["id"];
      if (owner && !strcmp(owner, "spotify")) {
        r.subtitle = "Spotify · 只能整個播放";
      } else {
        r.subtitle = "歌單 · " + std::to_string(c["items"]["total"] | 0u) + " 首";
      }
      break;
    }
    case ItemType::Album:
      r.subtitle = "專輯 · " + joinArtists(c["artists"]);
      truncate_utf8(r.subtitle, kSubMax);
      break;
    case ItemType::Artist:
      r.subtitle = "歌手";
      break;
    default:
      break;
  }
  return r;
}

void fillPaging(JsonVariantConst v, Page& out) {
  out.total = v["total"] | uint32_t(out.rows.size());
  out.offset = v["offset"] | 0u;
  out.hasNext = !v["next"].isNull();
}

}  // namespace

// ---------------- playback ----------------

JsonDocument playbackFilter() {
  JsonDocument f;
  f.to<JsonObject>();
  f["is_playing"] = true;
  f["progress_ms"] = true;
  f["shuffle_state"] = true;
  f["repeat_state"] = true;
  f["currently_playing_type"] = true;
  JsonObject root = f.as<JsonObject>();
  child(root, "context")["uri"] = true;
  JsonObject d = child(root, "device");
  for (const char* k : {"id", "name", "type", "is_active", "is_restricted", "supports_volume", "volume_percent"}) d[k] = true;
  trackFilter(child(root, "item"), true);
  return f;
}

void fromJson(JsonVariantConst v, Playback& out) {
  out = Playback{};
  if (v.isNull()) return;
  out.isPlaying = v["is_playing"] | false;
  out.progressMs = v["progress_ms"] | 0u;
  out.shuffle = v["shuffle_state"] | false;
  const char* rep = v["repeat_state"] | "off";
  out.repeat = !strcmp(rep, "context") ? RepeatMode::Context : !strcmp(rep, "track") ? RepeatMode::Track : RepeatMode::Off;
  out.contextUri = str(v["context"]["uri"], kIdMax + 24);
  if (!v["device"].isNull()) parseDevice(v["device"], out.device);
  JsonVariantConst item = v["item"];
  if (item.isNull() || !item.is<JsonObjectConst>()) return;
  out.hasItem = true;
  out.type = itemType(item["type"]);
  out.itemId = str(item["id"], kIdMax);
  out.itemUri = str(item["uri"], kIdMax + 24);
  out.title = str(item["name"], kTitleMax);
  out.durationMs = item["duration_ms"] | 0u;
  if (out.type == ItemType::Episode) {
    out.subtitle = str(item["show"]["name"], kSubMax);
    out.coverUrl300 = pickImage(item["images"], 300);
  } else {
    out.subtitle = joinArtists(item["artists"]);
    out.album = str(item["album"]["name"], kSubMax);
    out.coverUrl300 = pickImage(item["album"]["images"], 300);
  }
}

// ---------------- devices ----------------

JsonDocument devicesFilter() {
  JsonDocument f;
  JsonObject d = firstOf(f.to<JsonObject>(), "devices");
  for (const char* k : {"id", "name", "type", "is_active", "is_restricted", "supports_volume", "volume_percent"}) d[k] = true;
  return f;
}

void fromJson(JsonVariantConst v, std::vector<Device>& out) {
  out.clear();
  for (JsonVariantConst d : v["devices"].as<JsonArrayConst>()) {
    Device dev;
    parseDevice(d, dev);
    out.push_back(dev);
  }
}

// ---------------- pages ----------------

JsonDocument pageFilter(PageKind kind) {
  JsonDocument f;
  JsonObject root = f.to<JsonObject>();
  pagingFilter(root);
  auto searchPart = [&](const char* key) {
    JsonObject part = child(root, key);
    pagingFilter(part);
    return firstOf(part, "items");
  };
  switch (kind) {
    case PageKind::PlaylistItems:
      trackFilter(child(firstOf(root, "items"), "item"), true);
      break;
    case PageKind::SavedTracks:
    case PageKind::RecentlyPlayed:
      trackFilter(child(firstOf(root, "items"), "track"), true);
      break;
    case PageKind::AlbumTracks:
      trackFilter(firstOf(root, "items"), false);
      break;
    case PageKind::SearchTracks:
      trackFilter(searchPart("tracks"), true);
      break;
    case PageKind::SearchArtists:
      collectionFilter(searchPart("artists"));
      break;
    case PageKind::SearchAlbums:
      collectionFilter(searchPart("albums"));
      break;
    case PageKind::SearchPlaylists:
      collectionFilter(searchPart("playlists"));
      break;
    case PageKind::MyPlaylists:
    case PageKind::ArtistAlbums:
      collectionFilter(firstOf(root, "items"));
      break;
  }
  return f;
}

void fromJson(JsonVariantConst v, PageKind kind, Page& out) {
  out = Page{};
  JsonVariantConst page = v;
  switch (kind) {
    case PageKind::SearchTracks: page = v["tracks"]; break;
    case PageKind::SearchArtists: page = v["artists"]; break;
    case PageKind::SearchAlbums: page = v["albums"]; break;
    case PageKind::SearchPlaylists: page = v["playlists"]; break;
    default: break;
  }
  for (JsonVariantConst it : page["items"].as<JsonArrayConst>()) {
    if (it.isNull()) continue;  // search may return null entries
    switch (kind) {
      case PageKind::PlaylistItems:
        if (!it["item"].isNull()) out.rows.push_back(trackRow(it["item"], true));
        break;
      case PageKind::SavedTracks:
      case PageKind::RecentlyPlayed:
        if (!it["track"].isNull()) out.rows.push_back(trackRow(it["track"], true));
        break;
      case PageKind::AlbumTracks:
        out.rows.push_back(trackRow(it, false));
        break;
      case PageKind::SearchTracks:
        out.rows.push_back(trackRow(it, true));
        break;
      case PageKind::SearchArtists:
        out.rows.push_back(collectionRow(it, ItemType::Artist));
        break;
      case PageKind::SearchAlbums:
      case PageKind::ArtistAlbums:
        out.rows.push_back(collectionRow(it, ItemType::Album));
        break;
      case PageKind::MyPlaylists:
      case PageKind::SearchPlaylists:
        out.rows.push_back(collectionRow(it, ItemType::Playlist));
        break;
    }
  }
  fillPaging(page, out);
  if (kind == PageKind::RecentlyPlayed) out.hasNext = false;  // single page of 50 (spec 6.4 ③)
}

// ---------------- search ----------------

JsonDocument searchFilter() {
  JsonDocument f;
  JsonObject root = f.to<JsonObject>();
  JsonObject parts[4];
  const char* keys[4] = {"tracks", "artists", "albums", "playlists"};
  for (int i = 0; i < 4; ++i) {
    parts[i] = child(root, keys[i]);
    pagingFilter(parts[i]);
  }
  trackFilter(firstOf(parts[0], "items"), true);
  collectionFilter(firstOf(parts[1], "items"));
  collectionFilter(firstOf(parts[2], "items"));
  collectionFilter(firstOf(parts[3], "items"));
  return f;
}

void fromJson(JsonVariantConst v, SearchResults& out) {
  fromJson(v, PageKind::SearchTracks, out.tracks);
  fromJson(v, PageKind::SearchArtists, out.artists);
  fromJson(v, PageKind::SearchAlbums, out.albums);
  fromJson(v, PageKind::SearchPlaylists, out.playlists);
}

// ---------------- detail headers ----------------

JsonDocument detailFilter(ItemType type) {
  JsonDocument f;
  JsonObject root = f.to<JsonObject>();
  collectionFilter(root);
  if (type == ItemType::Album) child(root, "tracks")["total"] = true;
  return f;
}

void fromJson(JsonVariantConst v, ItemType type, DetailHeader& out) {
  out = DetailHeader{};
  out.type = type;
  out.id = str(v["id"], kIdMax);
  out.uri = str(v["uri"], kIdMax + 24);
  out.title = str(v["name"], kTitleMax);
  out.coverUrl = pickImage(v["images"], 64);
  switch (type) {
    case ItemType::Playlist:
      out.total = v["items"]["total"] | 0u;
      break;
    case ItemType::Album:
      out.subtitle = joinArtists(v["artists"]);
      out.total = v["total_tracks"] | (v["tracks"]["total"] | 0u);
      break;
    case ItemType::Artist:
      out.subtitle = "歌手";
      break;
    default:
      break;
  }
}

// ---------------- misc ----------------

void fromJson(JsonVariantConst v, TokenResponse& out) {
  out = TokenResponse{};
  out.accessToken = v["access_token"] | "";
  out.refreshToken = v["refresh_token"] | "";
  out.expiresIn = v["expires_in"] | 0u;
  if (v["error"].is<const char*>()) out.error = v["error"].as<const char*>();
}

void fromJson(JsonVariantConst v, ApiErrorBody& out) {
  out = ApiErrorBody{};
  JsonVariantConst e = v["error"];
  out.status = e["status"] | 0;
  out.reason = e["reason"] | "";
  out.message = str(e["message"], kSubMax);
}

bool containsFromJson(JsonVariantConst v) { return v[0] | false; }

}  // namespace sp
