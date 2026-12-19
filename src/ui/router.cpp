// Screen navigation and global event handling. Now Playing lives for the whole session;
// every other screen is created when shown and deleted when left (saves RAM).
#include <Arduino.h>

#include <vector>

#include "app/images.h"
#include "ui.h"

namespace {
struct Entry {
  ScreenId id;
  RouteArg arg;
};

struct ScreenFns {
  lv_obj_t* (*create)(const RouteArg*);
  void (*on_event)(Event&);
  void (*on_destroy)();
};

const ScreenFns kScreens[] = {
    {now_playing_create, now_playing_on_event, now_playing_on_destroy},
    {library_create, library_on_event, library_on_destroy},
    {detail_create, detail_on_event, detail_on_destroy},
    {search_create, search_on_event, search_on_destroy},
    {keyboard_create, keyboard_on_event, keyboard_on_destroy},
    {devices_create, devices_on_event, devices_on_destroy},
    {settings_create, settings_on_event, settings_on_destroy},
    {wifi_setup_create, wifi_setup_on_event, wifi_setup_on_destroy},
    {login_create, login_on_event, login_on_destroy},
};

lv_obj_t* now_playing_scr = nullptr;
lv_obj_t* current_scr = nullptr;  // non-NowPlaying screen being shown
std::vector<Entry> stack;          // stack.back() is the current screen

const ScreenFns& fns(ScreenId id) { return kScreens[int(id)]; }

void leave_current() {
  if (current_scr) {
    fns(stack.back().id).on_destroy();
    lv_obj_t* old = current_scr;
    current_scr = nullptr;
    lv_obj_delete_async(old);
  }
}

void enter(const Entry& e) {
  if (e.id == ScreenId::NowPlaying) {
    if (!now_playing_scr) now_playing_scr = now_playing_create(nullptr);
    lv_screen_load(now_playing_scr);
    return;
  }
  current_scr = fns(e.id).create(&e.arg);
  lv_screen_load(current_scr);
}
}  // namespace

void router_init() {
  now_playing_scr = now_playing_create(nullptr);
  stack.clear();
  stack.push_back({ScreenId::NowPlaying, {}});
  lv_screen_load(now_playing_scr);
}

ScreenId router_current() { return stack.back().id; }

void router_show(ScreenId id, const RouteArg* arg) {
  if (id == ScreenId::NowPlaying) {
    router_home();
    return;
  }
  // Leaving Now Playing frees its widgets (~14 KB of heap): list screens need it.
  if (router_current() == ScreenId::NowPlaying && now_playing_scr) {
    now_playing_on_destroy();
    lv_obj_delete_async(now_playing_scr);
    now_playing_scr = nullptr;
  }
  leave_current();
  Entry e{id, arg ? *arg : RouteArg{}};
  // Showing the same kind of screen again replaces it instead of growing the stack.
  if (stack.size() > 1 && stack.back().id == id && id != ScreenId::Detail) stack.pop_back();
  // Setup screens are roots of their own.
  if (id == ScreenId::WifiSetup || id == ScreenId::Login) stack.resize(1);
  stack.push_back(e);
  if (stack.size() > 8) stack.erase(stack.begin() + 1);
  enter(e);
}

void router_back() {
  if (stack.size() <= 1) return;
  leave_current();
  stack.pop_back();
  enter(stack.back());
}

void router_home() {
  if (router_current() == ScreenId::NowPlaying) return;
  leave_current();
  stack.resize(1);
  enter(stack.back());
}

void router_dispatch(Event& e) {
  UiState& st = ui_state();
  switch (e.type) {
    case EvtType::Playback:
      st.playback = *static_cast<sp::Playback*>(e.payload);
      st.loggedIn = true;
      break;
    case EvtType::Liked: st.liked = e.a != 0; break;
    case EvtType::Cover:
      if (e.a == 0) images_mark_updated(0);
      else ui_thumbs_on_loaded(e.a);
      break;
    case EvtType::Error: ui_toast(*static_cast<std::string*>(e.payload)); break;
    case EvtType::Online:
      st.online = true;
      ui_offline_banner(false);
      break;
    case EvtType::Offline:
      st.online = false;
      if (e.a) router_show(ScreenId::WifiSetup);  // no WiFi configured yet
      else ui_offline_banner(true);
      break;
    case EvtType::NeedsLogin: {
      st.loggedIn = false;
      RouteArg a{};
      a.type = e.a ? sp::ItemType::Unknown : sp::ItemType::Track;  // text set below
      strlcpy(a.text, e.a ? "需要重新登入" : "登入 Spotify", sizeof(a.text));
      if (router_current() != ScreenId::WifiSetup) router_show(ScreenId::Login, &a);
      break;
    }
    case EvtType::PortalInfo: st.portalUrl = *static_cast<std::string*>(e.payload); break;
    case EvtType::LoginOk:
      st.loggedIn = true;
      router_home();
      break;
    default: break;
  }
  // Now Playing always tracks playback; the current screen gets everything.
  if (e.type == EvtType::Playback || e.type == EvtType::Liked || e.type == EvtType::Cover)
    now_playing_on_event(e);
  if (router_current() != ScreenId::NowPlaying) fns(router_current()).on_event(e);
}
