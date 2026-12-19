#include <unity.h>

#include <ArduinoJson.h>

#include <string>

#include "fixtures.h"
#include "parse.h"
#include "utf8.h"

using namespace sp;

void setUp() {}
void tearDown() {}

template <typename T>
static T parse(const char* json, JsonDocument filter) {
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, json, DeserializationOption::Filter(filter));
  TEST_ASSERT_FALSE_MESSAGE(err, err.c_str());
  T out{};
  fromJson(doc.as<JsonVariantConst>(), out);
  return out;
}

static Page parsePage(const char* json, PageKind kind) {
  JsonDocument doc;
  TEST_ASSERT_FALSE(deserializeJson(doc, json, DeserializationOption::Filter(pageFilter(kind))));
  Page p;
  fromJson(doc.as<JsonVariantConst>(), kind, p);
  return p;
}

static bool valid_utf8(const std::string& s) {
  const char* p = s.c_str();
  uint32_t cp;
  while (*p) {
    if (!utf8_next(p, cp)) return false;
  }
  return true;
}

static void test_playback_track() {
  Playback p = parse<Playback>(FX_PLAYER_PLAYING, playbackFilter());
  TEST_ASSERT_TRUE(p.hasItem);
  TEST_ASSERT_TRUE(p.isPlaying);
  TEST_ASSERT_EQUAL(ItemType::Track, p.type);
  TEST_ASSERT_EQUAL_STRING("Love Me", p.title.c_str());
  TEST_ASSERT_EQUAL_STRING("Lil Tecca", p.subtitle.c_str());
  TEST_ASSERT_EQUAL_STRING("We Love You Tecca", p.album.c_str());
  TEST_ASSERT_EQUAL_STRING("spotify:track:4e0FYxSROat25pH16zMTZI", p.itemUri.c_str());
  TEST_ASSERT_EQUAL_STRING("4e0FYxSROat25pH16zMTZI", p.itemId.c_str());
  TEST_ASSERT_TRUE(p.coverUrl300.rfind("https://i.scdn.co/image/ab67616d00001e02", 0) == 0);
  TEST_ASSERT_EQUAL_STRING("spotify:playlist:37i9dQZF1EIVv0VvJEuzS1", p.contextUri.c_str());
  TEST_ASSERT_EQUAL_UINT32(100182, p.progressMs);
  TEST_ASSERT_EQUAL_UINT32(117013, p.durationMs);
  TEST_ASSERT_TRUE(p.shuffle);
  TEST_ASSERT_EQUAL(RepeatMode::Context, p.repeat);
  TEST_ASSERT_EQUAL_STRING("DESKTOP-RE67C94", p.device.name.c_str());
  TEST_ASSERT_EQUAL(DeviceType::Computer, p.device.type);
  TEST_ASSERT_TRUE(p.device.supportsVolume);
  TEST_ASSERT_EQUAL_INT8(74, p.device.volumePercent);
}

static void test_playback_episode() {
  const char* json =
      R"({"is_playing":false,"progress_ms":5000,"currently_playing_type":"episode","repeat_state":"off",)"
      R"("shuffle_state":false,"device":{"id":"d1","name":"我的 iPhone","type":"Smartphone","is_active":true,)"
      R"("supports_volume":false,"volume_percent":null},"item":{"type":"episode","id":"e1","uri":"spotify:episode:e1",)"
      R"("name":"第 1 集","duration_ms":60000,"images":[{"url":"https://i.scdn.co/image/ep300","width":300}],)"
      R"("show":{"name":"好節目"}}})";
  Playback p = parse<Playback>(json, playbackFilter());
  TEST_ASSERT_TRUE(p.hasItem);
  TEST_ASSERT_EQUAL(ItemType::Episode, p.type);
  TEST_ASSERT_EQUAL_STRING("第 1 集", p.title.c_str());
  TEST_ASSERT_EQUAL_STRING("好節目", p.subtitle.c_str());
  TEST_ASSERT_EQUAL_STRING("https://i.scdn.co/image/ep300", p.coverUrl300.c_str());
  TEST_ASSERT_EQUAL(DeviceType::Smartphone, p.device.type);
  TEST_ASSERT_FALSE(p.device.supportsVolume);
  TEST_ASSERT_EQUAL_INT8(-1, p.device.volumePercent);
}

static void test_playback_empty() {
  // HTTP 204 has no body: the caller passes a null variant.
  JsonDocument empty;
  Playback p;
  fromJson(empty.as<JsonVariantConst>(), p);
  TEST_ASSERT_FALSE(p.hasItem);
}

static void test_playback_null_fields() {
  Playback p = parse<Playback>(
      R"({"is_playing":true,"item":null,"device":{"name":"x","type":"Speaker","volume_percent":null}})", playbackFilter());
  TEST_ASSERT_FALSE(p.hasItem);
  TEST_ASSERT_EQUAL_INT8(-1, p.device.volumePercent);
  TEST_ASSERT_EQUAL(DeviceType::Speaker, p.device.type);
}

static void test_devices() {
  std::vector<Device> d = parse<std::vector<Device>>(FX_DEVICES, devicesFilter());
  TEST_ASSERT_EQUAL(1, d.size());
  TEST_ASSERT_EQUAL_STRING("DESKTOP-RE67C94", d[0].name.c_str());
  TEST_ASSERT_EQUAL(DeviceType::Computer, d[0].type);
  TEST_ASSERT_TRUE(d[0].isActive);
  std::vector<Device> u = parse<std::vector<Device>>(
      R"({"devices":[{"id":"a","name":"Car","type":"Automobile"},{"id":"b","name":"TV","type":"TV"}]})", devicesFilter());
  TEST_ASSERT_EQUAL(DeviceType::Other, u[0].type);
  TEST_ASSERT_EQUAL(DeviceType::TV, u[1].type);
}

static void test_page_playlists() {
  Page p = parsePage(FX_ME_PLAYLISTS, PageKind::MyPlaylists);
  TEST_ASSERT_EQUAL(6, p.rows.size());
  TEST_ASSERT_EQUAL_UINT32(6, p.total);
  TEST_ASSERT_FALSE(p.hasNext);
  TEST_ASSERT_EQUAL(ItemType::Playlist, p.rows[1].type);
  TEST_ASSERT_EQUAL_STRING("我的歌單 1", p.rows[1].title.c_str());
  TEST_ASSERT_EQUAL_STRING("歌單 · 43 首", p.rows[1].subtitle.c_str());
  TEST_ASSERT_TRUE(p.rows[1].uri.rfind("spotify:playlist:", 0) == 0);
  Page s = parsePage(R"({"total":1,"next":null,"items":[{"type":"playlist","id":"37i9x","uri":"spotify:playlist:37i9x",)"
                     R"("name":"Daily Mix 1","owner":{"id":"spotify"},"items":{"total":50},"images":[]}]})",
                     PageKind::MyPlaylists);
  TEST_ASSERT_EQUAL_STRING("Spotify · 只能整個播放", s.rows[0].subtitle.c_str());
}

static void test_page_playlist_items() {
  Page p = parsePage(FX_PLAYLIST_ITEMS, PageKind::PlaylistItems);
  TEST_ASSERT_EQUAL(43, p.rows.size());
  TEST_ASSERT_EQUAL_UINT32(43, p.total);
  TEST_ASSERT_FALSE(p.hasNext);
  TEST_ASSERT_EQUAL(ItemType::Track, p.rows[0].type);
  TEST_ASSERT_EQUAL_STRING("Bad Apple!!", p.rows[0].title.c_str());
  TEST_ASSERT_EQUAL_STRING("nomico · 10th Anniversary Bad Apple!!", p.rows[0].subtitle.c_str());
  TEST_ASSERT_TRUE(p.rows[0].thumbUrl.rfind("https://i.scdn.co/image/", 0) == 0);
  TEST_ASSERT_TRUE(p.rows[0].durationMs > 0);
}

static void test_page_saved_and_recent() {
  Page s = parsePage(FX_SAVED_TRACKS, PageKind::SavedTracks);
  TEST_ASSERT_EQUAL(23, s.rows.size());
  TEST_ASSERT_EQUAL_STRING("Love Sosa", s.rows[0].title.c_str());
  Page r = parsePage(FX_RECENTLY_PLAYED, PageKind::RecentlyPlayed);
  TEST_ASSERT_EQUAL(29, r.rows.size());
  TEST_ASSERT_EQUAL_STRING("閣愛妳一擺", r.rows[0].title.c_str());
  TEST_ASSERT_FALSE(r.hasNext);  // recently played is a single page here (cursor paging not used)
}

static void test_page_album_tracks() {
  Page p = parsePage(FX_ALBUM_TRACKS, PageKind::AlbumTracks);
  TEST_ASSERT_EQUAL(18, p.rows.size());
  TEST_ASSERT_EQUAL_STRING("Ransom", p.rows[0].title.c_str());
  TEST_ASSERT_EQUAL_STRING("Lil Tecca", p.rows[0].subtitle.c_str());
  TEST_ASSERT_EQUAL_STRING("", p.rows[0].thumbUrl.c_str());
}

static void test_page_artist_albums() {
  Page p = parsePage(FX_ARTIST_ALBUMS, PageKind::ArtistAlbums);
  TEST_ASSERT_EQUAL(10, p.rows.size());
  TEST_ASSERT_EQUAL_UINT32(39, p.total);
  TEST_ASSERT_TRUE(p.hasNext);
  TEST_ASSERT_EQUAL(ItemType::Album, p.rows[0].type);
  TEST_ASSERT_EQUAL_STRING("DOPAMINE", p.rows[0].title.c_str());
  TEST_ASSERT_EQUAL_STRING("專輯 · Lil Tecca", p.rows[0].subtitle.c_str());
}

static void test_search() {
  SearchResults r = parse<SearchResults>(FX_SEARCH, searchFilter());
  TEST_ASSERT_EQUAL(10, r.tracks.rows.size());
  TEST_ASSERT_EQUAL(10, r.artists.rows.size());
  TEST_ASSERT_EQUAL(10, r.albums.rows.size());
  TEST_ASSERT_EQUAL(8, r.playlists.rows.size());  // two null entries are skipped
  TEST_ASSERT_EQUAL_STRING("晴天", r.tracks.rows[0].title.c_str());
  TEST_ASSERT_EQUAL_STRING("Jay Chou", r.artists.rows[0].title.c_str());
  TEST_ASSERT_EQUAL_STRING("歌手", r.artists.rows[0].subtitle.c_str());
  TEST_ASSERT_EQUAL_STRING("尋找周杰倫", r.albums.rows[0].title.c_str());
}

static void test_detail_playlist() {
  JsonDocument doc;
  TEST_ASSERT_FALSE(deserializeJson(doc, FX_PLAYLIST, DeserializationOption::Filter(detailFilter(ItemType::Playlist))));
  DetailHeader h;
  fromJson(doc.as<JsonVariantConst>(), ItemType::Playlist, h);
  TEST_ASSERT_EQUAL_STRING("我的歌單 1", h.title.c_str());
  TEST_ASSERT_EQUAL_UINT32(43, h.total);
  TEST_ASSERT_TRUE(h.itemsReadable);
  TEST_ASSERT_TRUE(h.uri.rfind("spotify:playlist:", 0) == 0);
}

static void test_detail_album_and_artist() {
  JsonDocument doc;
  TEST_ASSERT_FALSE(deserializeJson(doc, FX_ALBUM, DeserializationOption::Filter(detailFilter(ItemType::Album))));
  DetailHeader a;
  fromJson(doc.as<JsonVariantConst>(), ItemType::Album, a);
  TEST_ASSERT_EQUAL_STRING("We Love You Tecca", a.title.c_str());
  TEST_ASSERT_EQUAL_STRING("Lil Tecca", a.subtitle.c_str());
  TEST_ASSERT_EQUAL_UINT32(18, a.total);
  TEST_ASSERT_TRUE(a.coverUrl.rfind("https://i.scdn.co/image/", 0) == 0);
  JsonDocument doc2;
  TEST_ASSERT_FALSE(deserializeJson(doc2, FX_ARTIST, DeserializationOption::Filter(detailFilter(ItemType::Artist))));
  DetailHeader r;
  fromJson(doc2.as<JsonVariantConst>(), ItemType::Artist, r);
  TEST_ASSERT_EQUAL_STRING("Lil Tecca", r.title.c_str());
  TEST_ASSERT_EQUAL_STRING("spotify:artist:4Ga1P7PMIsmqEZqhYZQgDo", r.uri.c_str());
}

static void test_token() {
  JsonDocument doc;
  TEST_ASSERT_FALSE(deserializeJson(doc, FX_TOKEN_REFRESH));
  TokenResponse t;
  fromJson(doc.as<JsonVariantConst>(), t);
  TEST_ASSERT_EQUAL_UINT32(3600, t.expiresIn);
  TEST_ASSERT_EQUAL_STRING("FAKE_ACCESS", t.accessToken.c_str());
  TEST_ASSERT_EQUAL_STRING("FAKE_REFRESH", t.refreshToken.c_str());
  JsonDocument e;
  deserializeJson(e, R"({"error":"invalid_grant","error_description":"Refresh token revoked"})");
  TokenResponse te;
  fromJson(e.as<JsonVariantConst>(), te);
  TEST_ASSERT_EQUAL_STRING("invalid_grant", te.error.c_str());
  TEST_ASSERT_TRUE(te.accessToken.empty());
}

static void test_error_reason() {
  JsonDocument a, b;
  deserializeJson(a, FX_ERROR_NO_ACTIVE_DEVICE);
  deserializeJson(b, FX_ERROR_QUOTA);
  ApiErrorBody ea, eb;
  fromJson(a.as<JsonVariantConst>(), ea);
  fromJson(b.as<JsonVariantConst>(), eb);
  TEST_ASSERT_EQUAL_STRING("NO_ACTIVE_DEVICE", ea.reason.c_str());
  TEST_ASSERT_EQUAL(404, ea.status);
  TEST_ASSERT_EQUAL_STRING("QUOTA_EXCEEDED", eb.reason.c_str());
}

static void test_contains() {
  JsonDocument d;
  deserializeJson(d, "[true]");
  TEST_ASSERT_TRUE(containsFromJson(d.as<JsonVariantConst>()));
  deserializeJson(d, "[false]");
  TEST_ASSERT_FALSE(containsFromJson(d.as<JsonVariantConst>()));
}

static void test_truncate_utf8() {
  std::string s = "晴天晴天";
  truncate_utf8(s, 10);
  TEST_ASSERT_EQUAL_STRING("晴天…", s.c_str());
  TEST_ASSERT_TRUE(valid_utf8(s));
  std::string a = "Blinding Lights";
  truncate_utf8(a, 8);
  TEST_ASSERT_EQUAL_STRING("Blind…", a.c_str());
  TEST_ASSERT_TRUE(a.size() <= 8);
  std::string e = "ab\xF0\x9F\x8E\xB5" "cd";  // ab🎵cd
  truncate_utf8(e, 6);
  TEST_ASSERT_TRUE(valid_utf8(e));
  TEST_ASSERT_TRUE(e.size() <= 6);
  std::string short_s = "晴天";
  truncate_utf8(short_s, 10);
  TEST_ASSERT_EQUAL_STRING("晴天", short_s.c_str());
}

static void test_long_mosaic_url_kept() {
  // Spotify mosaic playlist images have ~190-character URLs.
  const char* url =
      "https://mosaic.scdn.co/60/ab67616d00001e021bed192de13d5ac9e82250ccab67616d00001e0234600e0d86be12920c373859"
      "ab67616d00001e02598f07f8f668fa83999cae87ab67616d00001e02e5deed39f06395c8c5936656";
  std::string json = std::string(R"({"total":1,"next":null,"items":[{"type":"playlist","id":"p","uri":"spotify:playlist:p",)") +
                     R"("name":"Mix","owner":{"id":"u"},"items":{"total":3},"images":[{"url":")" + url +
                     R"(","width":60}]}]})";
  Page p = parsePage(json.c_str(), PageKind::MyPlaylists);
  TEST_ASSERT_EQUAL_STRING(url, p.rows[0].thumbUrl.c_str());
}

static void test_long_title_capped() {
  std::string longName;
  for (int i = 0; i < 170; ++i) longName += "晴";  // 510 bytes
  std::string json = std::string(R"({"is_playing":true,"item":{"type":"track","id":"t","uri":"spotify:track:t","name":")") +
                     longName + R"(","duration_ms":1000,"artists":[],"album":{"name":"a","images":[]}}})";
  Playback p = parse<Playback>(json.c_str(), playbackFilter());
  TEST_ASSERT_TRUE(p.title.size() <= kTitleMax);
  TEST_ASSERT_TRUE(valid_utf8(p.title));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_playback_track);
  RUN_TEST(test_playback_episode);
  RUN_TEST(test_playback_empty);
  RUN_TEST(test_playback_null_fields);
  RUN_TEST(test_devices);
  RUN_TEST(test_page_playlists);
  RUN_TEST(test_page_playlist_items);
  RUN_TEST(test_page_saved_and_recent);
  RUN_TEST(test_page_album_tracks);
  RUN_TEST(test_page_artist_albums);
  RUN_TEST(test_search);
  RUN_TEST(test_detail_playlist);
  RUN_TEST(test_detail_album_and_artist);
  RUN_TEST(test_token);
  RUN_TEST(test_error_reason);
  RUN_TEST(test_contains);
  RUN_TEST(test_truncate_utf8);
  RUN_TEST(test_long_title_capped);
  RUN_TEST(test_long_mosaic_url_kept);
  return UNITY_END();
}
