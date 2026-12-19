// Filtered JSON -> model parsing for Spotify Web API responses (spec 6.2, plan Task 7).
// Usage: deserializeJson(doc, input, DeserializationOption::Filter(xxxFilter())); fromJson(doc, out);
#pragma once

#include <ArduinoJson.h>

#include <vector>

#include "models.h"

namespace sp {

enum class PageKind : uint8_t {
  MyPlaylists,
  PlaylistItems,
  SavedTracks,
  RecentlyPlayed,
  AlbumTracks,
  ArtistAlbums,
  SearchTracks,
  SearchArtists,
  SearchAlbums,
  SearchPlaylists
};

JsonDocument playbackFilter();
void fromJson(JsonVariantConst v, Playback& out);

JsonDocument devicesFilter();
void fromJson(JsonVariantConst v, std::vector<Device>& out);

JsonDocument pageFilter(PageKind kind);
void fromJson(JsonVariantConst v, PageKind kind, Page& out);

JsonDocument searchFilter();
void fromJson(JsonVariantConst v, SearchResults& out);

JsonDocument detailFilter(ItemType type);
void fromJson(JsonVariantConst v, ItemType type, DetailHeader& out);

// Token endpoint: success body, or {"error":"invalid_grant", ...}.
void fromJson(JsonVariantConst v, TokenResponse& out);
// Web API error: {"error":{"status","message","reason"}}.
void fromJson(JsonVariantConst v, ApiErrorBody& out);
// GET /me/library/contains -> [true]
bool containsFromJson(JsonVariantConst v);

}  // namespace sp
