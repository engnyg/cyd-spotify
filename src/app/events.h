// Network task -> UI events (plan Task 14). Payloads are heap objects owned by the receiver;
// free them with event_free() after handling.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "models.h"
#include "parse.h"
#include "sys/wifi_mgr.h"

enum class EvtType : uint8_t {
  Playback,      // payload sp::Playback*; a = 1 for an optimistic update after a control
  Cover,         // a = 0 main cover, a = slot + 1 for a thumbnail
  Liked,         // a = 1 liked, 0 not
  PageLoaded,    // payload PageEvt*
  DetailLoaded,  // payload DetailEvt*
  SearchLoaded,  // payload SearchEvt*
  Devices,       // payload DevicesEvt*
  Error,         // payload std::string* (toast text)
  Online,        //
  Offline,       //
  NeedsLogin,    // a = 1 when an existing login expired (re-login), 0 first login
  LoginOk,       //
  PortalInfo,    // payload std::string* (setup URL)
  WifiScanDone,  // payload std::vector<WifiNetwork>*
  WifiResult,    // a = 1 connected; payload std::string* error (when a = 0)
};

struct PageEvt {
  uint16_t requestId;
  sp::PageKind kind;
  sp::Page page;
  bool failed = false;  // request failed: show a retry instead of waiting forever
};

struct DetailEvt {
  uint16_t requestId;
  sp::DetailHeader header;
  sp::Page firstPage;
  bool failed = false;
};

struct SearchEvt {
  uint16_t requestId;
  std::string query;
  sp::SearchResults results;
  bool failed = false;
};

struct DevicesEvt {
  uint16_t requestId;
  std::vector<sp::Device> devices;
  bool failed = false;
};

struct Event {
  EvtType type;
  int32_t a = 0;
  void* payload = nullptr;
};

void event_free(Event& e);
