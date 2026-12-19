// Theme, shared state, widgets, thumbnails and power management.
#include <Arduino.h>

#include <cstring>
#include <vector>

#include "app/backend.h"
#include "app/images.h"
#include "fonts.h"
#include "hw/display.h"
#include "icons.h"
#include "sys/storage.h"
#include "timing_policy.h"
#include "ui.h"

const lv_font_t* FONT_BODY = &font_latin_14;
const lv_font_t* FONT_SMALL = &font_latin_12;
const lv_font_t* FONT_CJK = &font_cjk_16;
const lv_font_t* FONT_TITLE = &font_latin_18b;
const lv_font_t* FONT_ICON = &font_icons_22;
const lv_font_t* FONT_ICON_L = &font_icons_28;

UiState& ui_state() {
  static UiState s;
  return s;
}

void theme_init() {
  lv_display_t* d = lv_display_get_default();
  lv_theme_t* th = lv_theme_default_init(d, lv_color_hex(theme::kAccent), lv_color_hex(0xff6b6b), true, FONT_BODY);
  lv_display_set_theme(d, th);
}

uint16_t ui_send(Command c) {
  if (!c.b) c.b = backend_next_request_id();
  backend_send(c);
  return uint16_t(c.b);
}

lv_obj_t* ui_label(lv_obj_t* parent, const char* text, const lv_font_t* font, uint32_t color) {
  lv_obj_t* l = lv_label_create(parent);
  lv_label_set_text(l, text);
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
  return l;
}

void ui_single_line(lv_obj_t* label) {
  // The label's own font decides the line box; CJK fallback glyphs sit on the same baseline.
  lv_obj_set_height(label, lv_font_get_line_height(lv_obj_get_style_text_font(label, LV_PART_MAIN)));
}

lv_obj_t* ui_icon_button(lv_obj_t* parent, const char* icon, const lv_font_t* font, int size, lv_event_cb_t cb,
                         void* user) {
  lv_obj_t* b = lv_button_create(parent);
  lv_obj_remove_style_all(b);
  lv_obj_set_size(b, size, size);
  lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(theme::kRaised), LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(b, LV_OPA_COVER, LV_STATE_PRESSED);
  lv_obj_t* l = ui_label(b, icon, font, theme::kText);
  lv_obj_center(l);
  if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, user);
  lv_obj_set_ext_click_area(b, 4);
  return b;
}

lv_obj_t* ui_pill(lv_obj_t* parent, const char* icon, const char* text, bool primary, lv_event_cb_t cb) {
  lv_obj_t* b = lv_button_create(parent);
  lv_obj_remove_style_all(b);
  lv_obj_set_height(b, 26);
  lv_obj_set_width(b, LV_SIZE_CONTENT);
  lv_obj_set_style_pad_hor(b, 10, 0);
  lv_obj_set_style_radius(b, 13, 0);
  lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(primary ? theme::kAccent : theme::kRaised), 0);
  lv_obj_set_flex_flow(b, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(b, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(b, 3, 0);
  uint32_t fg = primary ? 0x000000 : theme::kText;
  if (icon) ui_label(b, icon, FONT_ICON, fg);
  if (text) ui_label(b, text, FONT_BODY, fg);
  if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, nullptr);
  return b;
}

lv_obj_t* ui_top_bar(lv_obj_t* parent, const char* leftIcon, const char* title, const char* rightIcon,
                     lv_event_cb_t onLeft, lv_event_cb_t onRight) {
  lv_obj_t* bar = lv_obj_create(parent);
  lv_obj_remove_style_all(bar);
  lv_obj_set_size(bar, 320, 32);
  lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(bar, lv_color_hex(0x181818), 0);
  lv_obj_set_style_border_side(bar, LV_BORDER_SIDE_BOTTOM, 0);
  lv_obj_set_style_border_width(bar, 1, 0);
  lv_obj_set_style_border_color(bar, lv_color_hex(theme::kDivider), 0);
  lv_obj_remove_flag(bar, LV_OBJ_FLAG_SCROLLABLE);
  if (leftIcon) {
    lv_obj_t* b = ui_icon_button(bar, leftIcon, FONT_ICON, 30, onLeft);
    lv_obj_align(b, LV_ALIGN_LEFT_MID, 3, 0);
  }
  if (title) {
    lv_obj_t* t = ui_label(bar, title, FONT_TITLE, theme::kText);
    lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(t, 320 - 2 * 40);
    ui_single_line(t);
    lv_obj_align(t, LV_ALIGN_LEFT_MID, 38, 0);
  }
  if (rightIcon) {
    lv_obj_t* b = ui_icon_button(bar, rightIcon, FONT_ICON, 30, onRight);
    lv_obj_align(b, LV_ALIGN_RIGHT_MID, -3, 0);
    lv_obj_set_style_text_color(lv_obj_get_child(b, 0), lv_color_hex(theme::kAccent), 0);
  }
  return bar;
}

lv_obj_t* ui_list(lv_obj_t* parent, int y, int h) {
  lv_obj_t* list = lv_obj_create(parent);
  lv_obj_remove_style_all(list);
  lv_obj_set_pos(list, 0, y);
  lv_obj_set_size(list, 320, h);
  lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_scroll_dir(list, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_ACTIVE);
  return list;
}

lv_obj_t* ui_list_row(lv_obj_t* list, const sp::ListRow& row, const lv_image_dsc_t* thumb, const char* rightIcon,
                      int height) {
  lv_obj_t* r = lv_obj_create(list);
  lv_obj_remove_style_all(r);
  lv_obj_set_size(r, 320, height);
  lv_obj_set_style_pad_hor(r, 8, 0);
  lv_obj_set_style_pad_column(r, 8, 0);
  lv_obj_set_style_border_side(r, LV_BORDER_SIDE_BOTTOM, 0);
  lv_obj_set_style_border_width(r, 1, 0);
  lv_obj_set_style_border_color(r, lv_color_hex(0x1d1d1d), 0);
  lv_obj_set_style_bg_color(r, lv_color_hex(theme::kRaised), LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(r, LV_OPA_COVER, LV_STATE_PRESSED);
  lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(r, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_remove_flag(r, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
  if (thumb) {
    lv_obj_t* img = lv_image_create(r);
    lv_image_set_src(img, thumb);
    lv_obj_set_size(img, 30, 30);
  }
  lv_obj_t* col = lv_obj_create(r);
  lv_obj_remove_style_all(col);
  lv_obj_set_flex_grow(col, 1);
  lv_obj_set_height(col, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
  lv_obj_remove_flag(col, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_t* t = ui_label(col, row.title.c_str(), FONT_BODY, theme::kText);
  lv_label_set_long_mode(t, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_width(t, lv_pct(100));
  ui_single_line(t);
  if (!row.subtitle.empty()) {
    lv_obj_t* s = ui_label(col, row.subtitle.c_str(), FONT_SMALL, theme::kMuted);
    lv_label_set_long_mode(s, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(s, lv_pct(100));
    ui_single_line(s);
  }
  if (rightIcon) ui_label(r, rightIcon, FONT_ICON, theme::kMuted);
  return r;
}

const char* ui_device_icon(sp::DeviceType t) {
  switch (t) {
    case sp::DeviceType::Smartphone: return ICON_SMARTPHONE;
    case sp::DeviceType::Computer: return ICON_COMPUTER;
    case sp::DeviceType::Speaker: return ICON_SPEAKER;
    case sp::DeviceType::TV: return ICON_TV;
    default: return ICON_DEVICES;
  }
}

std::string ui_time(uint32_t ms) {
  uint32_t s = ms / 1000;
  char buf[12];
  snprintf(buf, sizeof(buf), "%u:%02u", unsigned(s / 60), unsigned(s % 60));
  return buf;
}

// ---------------- chips ----------------
lv_obj_t* ui_chips(lv_obj_t* parent, const char* const* labels, int count, int selected, lv_event_cb_t cb) {
  lv_obj_t* row = lv_obj_create(parent);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, 320, 26);
  lv_obj_set_style_pad_hor(row, 6, 0);
  lv_obj_set_style_pad_column(row, 5, 0);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  for (int i = 0; i < count; ++i) {
    lv_obj_t* b = lv_button_create(row);
    lv_obj_remove_style_all(b);
    lv_obj_set_size(b, LV_SIZE_CONTENT, 20);
    lv_obj_set_style_pad_hor(b, 9, 0);
    lv_obj_set_style_radius(b, 10, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_t* l = ui_label(b, labels[i], FONT_SMALL, theme::kText);
    lv_obj_center(l);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, reinterpret_cast<void*>(intptr_t(i)));
  }
  ui_chips_select(row, selected);
  return row;
}

void ui_chips_select(lv_obj_t* chips, int index) {
  uint32_t n = lv_obj_get_child_count(chips);
  for (uint32_t i = 0; i < n; ++i) {
    lv_obj_t* b = lv_obj_get_child(chips, i);
    bool on = int(i) == index;
    lv_obj_set_style_bg_color(b, lv_color_hex(on ? theme::kAccent : theme::kRaised), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(b, 0), lv_color_hex(on ? 0x000000 : theme::kText), 0);
  }
}

// ---------------- toast / banner / confirm ----------------
namespace {
lv_obj_t* toast = nullptr;
lv_timer_t* toast_timer = nullptr;
lv_obj_t* banner = nullptr;

void toast_hide(lv_timer_t*) {
  if (toast) lv_obj_add_flag(toast, LV_OBJ_FLAG_HIDDEN);
}
}  // namespace

void ui_toast(const std::string& text) {
  if (text.empty()) return;
  if (!toast) {
    toast = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(toast);
    lv_obj_set_style_bg_opa(toast, LV_OPA_90, 0);
    lv_obj_set_style_bg_color(toast, lv_color_hex(0x333333), 0);
    lv_obj_set_style_radius(toast, 8, 0);
    lv_obj_set_style_pad_all(toast, 8, 0);
    lv_obj_set_size(toast, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_t* l = ui_label(toast, "", FONT_BODY, theme::kText);
    lv_obj_set_style_max_width(l, 280, 0);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_align(toast, LV_ALIGN_BOTTOM_MID, 0, -8);
    toast_timer = lv_timer_create(toast_hide, 2500, nullptr);
    lv_timer_set_repeat_count(toast_timer, -1);
  }
  lv_label_set_text(lv_obj_get_child(toast, 0), text.c_str());
  lv_obj_remove_flag(toast, LV_OBJ_FLAG_HIDDEN);
  lv_obj_align(toast, LV_ALIGN_BOTTOM_MID, 0, -8);
  lv_timer_reset(toast_timer);
}

void ui_offline_banner(bool show) {
  if (!banner) {
    banner = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(banner);
    lv_obj_set_size(banner, 320, 18);
    lv_obj_set_style_bg_opa(banner, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(banner, lv_color_hex(0x7a2a2a), 0);
    lv_obj_t* l = ui_label(banner, "離線，重新連線中…", FONT_SMALL, theme::kText);
    lv_obj_center(l);
    lv_obj_align(banner, LV_ALIGN_TOP_MID, 0, 0);
  }
  if (show) lv_obj_remove_flag(banner, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(banner, LV_OBJ_FLAG_HIDDEN);
}

namespace {
void confirm_close(lv_event_t* e) { lv_obj_delete(static_cast<lv_obj_t*>(lv_event_get_user_data(e))); }
}  // namespace

void ui_confirm(const char* text, const char* okText, lv_event_cb_t onOk) {
  lv_obj_t* mask = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(mask);
  lv_obj_set_size(mask, 320, 240);
  lv_obj_set_style_bg_opa(mask, LV_OPA_60, 0);
  lv_obj_set_style_bg_color(mask, lv_color_black(), 0);
  lv_obj_add_flag(mask, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_t* box = lv_obj_create(mask);
  lv_obj_set_size(box, 260, LV_SIZE_CONTENT);
  lv_obj_set_style_bg_color(box, lv_color_hex(theme::kPanel), 0);
  lv_obj_set_style_border_width(box, 0, 0);
  lv_obj_center(box);
  lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(box, 10, 0);
  lv_obj_t* l = ui_label(box, text, FONT_BODY, theme::kText);
  lv_obj_set_width(l, lv_pct(100));
  lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_t* row = lv_obj_create(box);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(row, 8, 0);
  lv_obj_t* cancel = ui_pill(row, nullptr, "取消", false, nullptr);
  lv_obj_add_event_cb(cancel, confirm_close, LV_EVENT_CLICKED, mask);
  lv_obj_t* ok = ui_pill(row, nullptr, okText, true, onOk);
  lv_obj_add_event_cb(ok, confirm_close, LV_EVENT_CLICKED, mask);
}

// ---------------- drawer ----------------
namespace {
lv_obj_t* drawer_mask = nullptr;

void drawer_close() {
  if (drawer_mask) {
    lv_obj_delete(drawer_mask);
    drawer_mask = nullptr;
  }
}

void drawer_go(lv_event_t* e) {
  auto id = ScreenId(intptr_t(lv_event_get_user_data(e)));
  drawer_close();
  if (id == ScreenId::NowPlaying) router_home();
  else router_show(id);
}

void drawer_mask_clicked(lv_event_t* e) {
  if (lv_event_get_target(e) == lv_event_get_current_target(e)) drawer_close();
}
}  // namespace

void ui_drawer_open() {
  drawer_close();
  drawer_mask = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(drawer_mask);
  lv_obj_set_size(drawer_mask, 320, 240);
  lv_obj_set_style_bg_opa(drawer_mask, LV_OPA_70, 0);
  lv_obj_set_style_bg_color(drawer_mask, lv_color_black(), 0);
  lv_obj_add_flag(drawer_mask, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(drawer_mask, drawer_mask_clicked, LV_EVENT_CLICKED, nullptr);
  lv_obj_t* panel = lv_obj_create(drawer_mask);
  lv_obj_remove_style_all(panel);
  lv_obj_set_size(panel, 150, 240);
  lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(panel, lv_color_hex(theme::kPanel), 0);
  lv_obj_set_style_pad_ver(panel, 6, 0);
  lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_COLUMN);
  lv_obj_add_flag(panel, LV_OBJ_FLAG_CLICKABLE);
  struct Item {
    const char* icon;
    const char* text;
    ScreenId id;
  };
  static const Item items[] = {{ICON_MUSIC_NOTE, "播放中", ScreenId::NowPlaying},
                               {ICON_LIBRARY_MUSIC, "資料庫", ScreenId::Library},
                               {ICON_SEARCH, "搜尋", ScreenId::Keyboard},
                               {ICON_DEVICES, "裝置", ScreenId::Devices},
                               {ICON_SETTINGS, "設定", ScreenId::Settings}};
  for (const Item& it : items) {
    lv_obj_t* r = lv_obj_create(panel);
    lv_obj_remove_style_all(r);
    lv_obj_set_size(r, 150, 40);
    lv_obj_set_style_pad_left(r, 12, 0);
    lv_obj_set_style_pad_column(r, 10, 0);
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(r, lv_color_hex(theme::kRaised), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(r, LV_OPA_COVER, LV_STATE_PRESSED);
    bool current = router_current() == it.id;
    uint32_t color = current ? theme::kAccent : theme::kText;
    ui_label(r, it.icon, FONT_ICON, color);
    ui_label(r, it.text, FONT_CJK, color);
    lv_obj_add_event_cb(r, drawer_go, LV_EVENT_CLICKED, reinterpret_cast<void*>(intptr_t(it.id)));
  }
  lv_obj_align(panel, LV_ALIGN_RIGHT_MID, 0, 0);
  lv_obj_set_style_translate_x(panel, 150, 0);
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, panel);
  lv_anim_set_values(&a, 150, 0);
  lv_anim_set_duration(&a, 200);
  lv_anim_set_exec_cb(&a, [](void* obj, int32_t v) { lv_obj_set_style_translate_x(static_cast<lv_obj_t*>(obj), v, 0); });
  lv_anim_start(&a);
}

// ---------------- thumbnails ----------------
namespace {
struct ThumbSlot {
  lv_obj_t* img = nullptr;
  std::string url;
};
ThumbSlot slots[kThumbSlots];
uint8_t next_slot = 0;

// A thumbnail image may be deleted (row dropped, screen left) while its download is in flight:
// forget it so the late "loaded" event never touches a freed object.
void on_thumb_deleted(lv_event_t* e) {
  lv_obj_t* img = lv_event_get_target_obj(e);
  for (auto& s : slots)
    if (s.img == img) s = ThumbSlot{};
}
}  // namespace

void ui_thumbs_reset() {
  for (auto& s : slots) s = ThumbSlot{};
  next_slot = 0;
}

void ui_thumb_request(lv_obj_t* img, const std::string& url) {
  if (url.empty() || !img) return;
  for (uint8_t i = 0; i < kThumbSlots; ++i) {
    if (slots[i].img == img && slots[i].url == url) return;  // already owns a slot
  }
  uint8_t s = next_slot;
  next_slot = uint8_t((next_slot + 1) % kThumbSlots);
  bool tracked = false;
  for (auto& slot : slots) tracked |= slot.img == img;
  if (!tracked) lv_obj_add_event_cb(img, on_thumb_deleted, LV_EVENT_DELETE, nullptr);
  slots[s].img = img;
  slots[s].url = url;
  lv_image_set_src(img, images_thumb(s));
  lv_obj_set_style_image_opa(img, LV_OPA_TRANSP, 0);  // shown once loaded
  Command c{};
  c.type = CmdType::LoadThumb;
  c.a = s;
  strlcpy(c.s1, url.c_str(), sizeof(c.s1));
  ui_send(c);
}

void ui_thumbs_on_loaded(int slotPlusOne) {
  int s = slotPlusOne - 1;
  if (s < 0 || s >= kThumbSlots) return;
  images_mark_updated(slotPlusOne);
  if (slots[s].img) {
    lv_obj_set_style_image_opa(slots[s].img, LV_OPA_COVER, 0);
    lv_obj_invalidate(slots[s].img);
  }
}

void ui_thumbs_refresh_visible(lv_obj_t* list) {
  lv_area_t la;
  lv_obj_get_coords(list, &la);
  uint32_t n = lv_obj_get_child_count(list);
  for (uint32_t i = 0; i < n; ++i) {
    lv_obj_t* row = lv_obj_get_child(list, i);
    lv_area_t ra;
    lv_obj_get_coords(row, &ra);
    if (ra.y2 < la.y1 || ra.y1 > la.y2) continue;
    lv_obj_t* img = lv_obj_get_child(row, 0);
    auto* url = static_cast<std::string*>(lv_obj_get_user_data(row));
    if (!img || !url || !lv_obj_check_type(img, &lv_image_class)) continue;
    bool owned = false;
    for (auto& s : slots) owned |= (s.img == img && s.url == *url);
    if (!owned) ui_thumb_request(img, *url);
  }
}

void ui_row_thumb(lv_obj_t* row, const std::string& url) {
  if (url.empty()) return;
  lv_obj_set_user_data(row, new std::string(url));
  lv_obj_add_event_cb(
      row, [](lv_event_t* e) { delete static_cast<std::string*>(lv_obj_get_user_data(lv_event_get_target_obj(e))); },
      LV_EVENT_DELETE, nullptr);
  // Requested by ui_thumbs_refresh_visible() once the row is on screen (the command queue is
  // small; a 50-row page must not flood it).
}

// ---------------- power ----------------
namespace {
uint32_t last_touch = 0;
uint32_t last_activity_sent = 0;
sp::ScreenPower power = sp::ScreenPower::On;
bool swallowing = false;
}  // namespace

bool ui_touch_filter() {
  uint32_t now = millis();
  bool wasOn = power == sp::ScreenPower::On;
  last_touch = now;
  if (now - last_activity_sent > 1000) {
    last_activity_sent = now;
    Command c{};
    c.type = CmdType::Activity;
    backend_send(c);
  }
  if (!wasOn) {
    swallowing = true;  // this touch only wakes the screen
    power = sp::ScreenPower::On;
    display_set_brightness(uint8_t(storage::getU32(storage::kBrightness, 80)));
  }
  return !swallowing;
}

void ui_power_tick() {
  static uint32_t last_check = 0;
  uint32_t now = millis();
  int x, y;
  if (swallowing && !display_touch_raw(x, y)) swallowing = false;  // released
  if (now - last_check < 500) return;
  last_check = now;
  if (!last_touch) last_touch = now;
  const auto& pb = ui_state().playback;
  sp::ScreenPower p = sp::screenPowerFor(now - last_touch, pb.hasItem && pb.isPlaying);
  if (p == power) return;
  power = p;
  uint8_t level = p == sp::ScreenPower::On ? uint8_t(storage::getU32(storage::kBrightness, 80))
                  : p == sp::ScreenPower::Dimmed ? 10
                                                 : 0;
  display_set_brightness(level);
}
