// UI layer (spec 6.4, approved v3 mockup): theme, router, shared widgets, screens.
// Everything here runs on the UI task (Arduino loop) only — LVGL is not thread-safe.
#pragma once

#include <lvgl.h>

#include <cstdint>
#include <string>

#include "app/commands.h"
#include "app/events.h"
#include "models.h"

// ---------------- theme ----------------
namespace theme {
inline constexpr uint32_t kBg = 0x121212;
inline constexpr uint32_t kPanel = 0x1e1e1e;
inline constexpr uint32_t kRaised = 0x2a2a2a;
inline constexpr uint32_t kKey = 0x3a3a3a;
inline constexpr uint32_t kAccent = 0x1ed760;
inline constexpr uint32_t kText = 0xeeeeee;
inline constexpr uint32_t kSub = 0xb3b3b3;
inline constexpr uint32_t kMuted = 0x8a8a8a;
inline constexpr uint32_t kDivider = 0x262626;
}  // namespace theme

extern const lv_font_t* FONT_BODY;   // 14 px (CJK falls back to 16 px)
extern const lv_font_t* FONT_SMALL;  // 12 px
extern const lv_font_t* FONT_CJK;    // 16 px
extern const lv_font_t* FONT_TITLE;  // 18 px bold
extern const lv_font_t* FONT_ICON;   // 22 px icons
extern const lv_font_t* FONT_ICON_L; // 28 px icons

void theme_init();

// ---------------- shared UI state ----------------
struct UiState {
  sp::Playback playback;
  bool liked = false;
  bool online = false;
  bool loggedIn = false;
  std::string portalUrl;
};
UiState& ui_state();

// ---------------- router ----------------
enum class ScreenId : uint8_t { NowPlaying, Library, Detail, Search, Keyboard, Devices, Settings, WifiSetup, Login };

enum class KeyboardPurpose : uint8_t { Search, WifiPassword };

// Small POD copied into the navigation stack.
struct RouteArg {
  sp::ItemType type = sp::ItemType::Unknown;
  KeyboardPurpose purpose = KeyboardPurpose::Search;
  char id[64] = {};
  char text[160] = {};  // detail title / search query / WiFi SSID
};

void router_init();
void router_show(ScreenId id, const RouteArg* arg = nullptr);
void router_back();
void router_home();  // back to Now Playing, clearing the stack
ScreenId router_current();
void router_dispatch(Event& e);

// ---------------- widgets ----------------
void ui_toast(const std::string& text);
void ui_offline_banner(bool show);
// Top bar: left icon button, title, right icon button (nullptr icon = none). Returns the bar.
lv_obj_t* ui_top_bar(lv_obj_t* parent, const char* leftIcon, const char* title, const char* rightIcon,
                     lv_event_cb_t onLeft, lv_event_cb_t onRight);
// Icon-only button with a transparent background.
lv_obj_t* ui_icon_button(lv_obj_t* parent, const char* icon, const lv_font_t* font, int size, lv_event_cb_t cb,
                         void* user = nullptr);
// Pill button ("播放").
lv_obj_t* ui_pill(lv_obj_t* parent, const char* icon, const char* text, bool primary, lv_event_cb_t cb);
// Scrollable vertical list container filling the area below y.
lv_obj_t* ui_list(lv_obj_t* parent, int y, int h);
// A list row. thumb: image descriptor or nullptr; rightIcon may be nullptr.
lv_obj_t* ui_list_row(lv_obj_t* list, const sp::ListRow& row, const lv_image_dsc_t* thumb, const char* rightIcon,
                      int height = 38);
lv_obj_t* ui_label(lv_obj_t* parent, const char* text, const lv_font_t* font, uint32_t color);
// Makes a label exactly one line tall, so LV_LABEL_LONG_MODE_DOTS truncates instead of wrapping
// (with a content-sized height LVGL wraps long text onto extra lines that overlap the next row).
void ui_single_line(lv_obj_t* label);
void ui_drawer_open();
// Chip tabs ("歌單 / 喜歡的歌 / 最近播放"). Returns the container; cb gets the index as user data.
lv_obj_t* ui_chips(lv_obj_t* parent, const char* const* labels, int count, int selected, lv_event_cb_t cb);
void ui_chips_select(lv_obj_t* chips, int index);
void ui_confirm(const char* text, const char* okText, lv_event_cb_t onOk);
const char* ui_device_icon(sp::DeviceType t);
std::string ui_time(uint32_t ms);

// Thumbnail slots shared by list screens (spec 6.4 ③): assigns a slot to a row's image and
// requests the download. Call ui_thumbs_reset() when a list screen is created.
void ui_thumbs_reset();
void ui_thumb_request(lv_obj_t* img, const std::string& url);
void ui_thumbs_on_loaded(int slotPlusOne);
// Re-requests thumbnails for rows visible in a scrolled list.
void ui_thumbs_refresh_visible(lv_obj_t* list);
// Attaches the thumbnail URL to a row (freed with the row); see ui_thumbs_refresh_visible().
void ui_row_thumb(lv_obj_t* row, const std::string& url);

// Sends a command to the network task with a fresh request id; returns that id.
uint16_t ui_send(Command c);

// ---------------- screens ----------------
#define UI_SCREEN(name)                        \
  lv_obj_t* name##_create(const RouteArg* arg); \
  void name##_on_event(Event& e);              \
  void name##_on_destroy();

UI_SCREEN(now_playing)
UI_SCREEN(library)
UI_SCREEN(detail)
UI_SCREEN(search)
UI_SCREEN(keyboard)
UI_SCREEN(devices)
UI_SCREEN(settings)
UI_SCREEN(wifi_setup)
UI_SCREEN(login)
#undef UI_SCREEN

// Power management (spec 6.4 shared behaviour): call every loop.
void ui_power_tick();
// Touch filter: returns false (swallow) when the touch only wakes the screen.
bool ui_touch_filter();
