// UI -> network task commands (plan Task 14). Fixed-size POD so FreeRTOS queues can copy them.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

enum class CmdType : uint8_t {
  PlayPause,      //
  Next,           //
  Prev,           //
  Seek,           // a = position ms
  SetVolume,      // a = percent
  ToggleShuffle,  // a = desired state (0/1)
  CycleRepeat,    //
  ToggleLike,     //
  PlayContext,    // s1 = context uri, s2 = offset track uri (may be empty)
  PlayUris,       // uris (owned by the receiver)
  Queue,          // s1 = uri
  LoadLibrary,    // a = LibraryTab, b = request id
  LoadDetail,     // a = sp::ItemType, s1 = id, b = request id
  LoadMore,       // a = sp::PageKind, s1 = id (detail) , c = offset, b = request id
  Search,         // s2 = query, b = request id
  SearchMore,     // a = sp::ItemType, s2 = query, c = offset, b = request id
  LoadDevices,    // b = request id
  Transfer,       // s1 = device id
  LoadThumb,      // a = slot, s1 = image url
  Activity,       // user touched the screen
  StartLogin,     //
  Logout,         //
  WifiScan,       //
  WifiConnect,    // s1 = ssid, s2 = password
  WifiForget,     //
  DevTls,         // dev shell: TLS diagnostics
};

enum class LibraryTab : uint8_t { Playlists, Liked, Recent };

struct Command {
  CmdType type;
  int32_t a = 0;
  int32_t b = 0;
  int32_t c = 0;
  char s1[248] = {};  // long enough for mosaic image URLs (~190 chars)
  char s2[160] = {};
  std::vector<std::string>* uris = nullptr;
};
