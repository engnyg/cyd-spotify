// UI layer (spec 6.4, approved v3 mockup): theme, router, shared widgets, screens.
// Everything here runs on the UI task (Arduino loop) only — LVGL is not thread-safe.
#pragma once

#include <lvgl.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "app/commands.h"
#include "app/events.h"
#include "app/images.h"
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

// Thumbnails: each image owns a fixed slot (pooled list row k uses slot k; the Detail header
// uses kHeaderThumbSlot). The image stays transparent until its own download has finished.
inline constexpr uint8_t kHeaderThumbSlot = kThumbSlots - 1;
void ui_thumb_request(lv_obj_t* img, const std::string& url, uint8_t slot);
void ui_thumb_clear(uint8_t slot);  // forget the slot's image (it is being re-bound or deleted)
// Cover event a != 0: (slot + 1) | generation << 8.
void ui_thumbs_on_loaded(int32_t a);

// A scrolling list that keeps widgets only for the rows on screen: a row widget costs ~2.5 KB of
// heap, too much for a 40-row list on a board without PSRAM. Pooled row widgets are re-bound to
// rows while scrolling. Rows are owned by the screen and passed by pointer.
class VList {
 public:
  using RowHandler = void (*)(size_t index);  // index into the bound rows
  struct Options {
    bool chevronForCollections = false;  // chevron on playlist / album / artist rows
    bool showDuration = false;           // track length on the right
    uint8_t thumbSlots = kThumbSlots;    // pooled rows that may show a thumbnail
  };
  void create(lv_obj_t* parent, int y, int h, RowHandler onClick, RowHandler onLong, Options opt);
  void detach();  // the screen is being deleted
  // Shows rows (scrolls to the top when the vector changes). Call refresh() after changing them.
  void bind(const std::vector<sp::ListRow>* rows);
  // Rows were appended, or removedFront rows dropped from the front (the view stays in place).
  void refresh(size_t removedFront = 0);
  // A message instead of the rows ("載入中…"); onTap makes it tappable (retry).
  void message(const char* text, lv_event_cb_t onTap = nullptr);
  bool nearBottom() const;
  lv_obj_t* box() const { return box_; }

 private:
  static constexpr int kRowH = 38;
  static constexpr int kMaxPool = 8;
  static void onScroll(lv_event_t* e);
  static void onScrollEnd(lv_event_t* e);
  static void onRowClick(lv_event_t* e);
  static void onRowLong(lv_event_t* e);
  void layout(bool loadThumbs);
  void bindRow(int k, size_t index, bool requestThumb);
  void requestThumbs();
  lv_obj_t* makeRow(int k);

  lv_obj_t* box_ = nullptr;
  lv_obj_t* spacer_ = nullptr;
  lv_obj_t* msg_ = nullptr;
  lv_obj_t* pool_[kMaxPool] = {};
  size_t bound_[kMaxPool] = {};  // row index each pooled widget shows (SIZE_MAX: none)
  int poolSize_ = 0;
  const std::vector<sp::ListRow>* rows_ = nullptr;
  RowHandler onClick_ = nullptr;
  RowHandler onLong_ = nullptr;
  Options opt_;
};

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

// Free byte-addressable heap (what malloc and LVGL use; ESP.getFreeHeap() also counts IRAM that
// only takes 32-bit accesses).
size_t ui_heap_free();
// Below this, list screens stop adding rows / loading pages instead of running the heap dry.
inline constexpr size_t kUiHeapReserve = 16 * 1024;

// Power management (spec 6.4 shared behaviour): call every loop.
void ui_power_tick();
// Touch filter: returns false (swallow) when the touch only wakes the screen.
bool ui_touch_filter();
