// ① Now Playing (v3 mockup): cover 132 px, title/artist/album, device, shuffle/repeat,
// progress (seek), heart / prev / play-pause / next / volume.
#include <Arduino.h>

#include "app/images.h"
#include "hw/display.h"
#include "icons.h"
#include "playback_clock.h"
#include "sys/storage.h"
#include "token_state.h"
#include "ui.h"

namespace {
lv_obj_t* scr = nullptr;  // null while another screen is shown (the screen is ~14 KB of heap)
lv_obj_t *cover, *title, *artist, *album, *device_icon, *device_name;
lv_obj_t *shuffle_btn, *repeat_btn, *heart_btn, *play_btn, *volume_btn, *warn_icon;
lv_obj_t *progress, *time_pos, *time_dur;
lv_obj_t *idle_panel, *main_panel;
lv_obj_t* volume_pop = nullptr;
lv_timer_t *tick_timer = nullptr, *volume_timer = nullptr;
sp::PlaybackClock clock_;
bool dragging = false;
uint32_t last_volume_send = 0;

void send(CmdType t, int32_t a = 0) {
  Command c{};
  c.type = t;
  c.a = a;
  ui_send(c);
}

void set_icon(lv_obj_t* btn, const char* icon, uint32_t color) {
  lv_obj_t* l = lv_obj_get_child(btn, 0);
  lv_label_set_text(l, icon);
  lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
}

void refresh() {
  const sp::Playback& pb = ui_state().playback;
  bool has = pb.hasItem;
  if (has) lv_obj_add_flag(idle_panel, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_remove_flag(idle_panel, LV_OBJ_FLAG_HIDDEN);
  if (!has) return;
  lv_label_set_text(title, pb.title.c_str());
  lv_label_set_text(artist, pb.subtitle.c_str());
  lv_label_set_text(album, pb.album.c_str());
  lv_label_set_text(device_icon, ui_device_icon(pb.device.type));
  lv_label_set_text(device_name, pb.device.name.c_str());
  set_icon(shuffle_btn, ICON_SHUFFLE, pb.shuffle ? theme::kAccent : theme::kText);
  set_icon(repeat_btn, pb.repeat == sp::RepeatMode::Track ? ICON_REPEAT_ONE : ICON_REPEAT,
           pb.repeat == sp::RepeatMode::Off ? theme::kText : theme::kAccent);
  lv_label_set_text(lv_obj_get_child(play_btn, 0), pb.isPlaying ? ICON_PAUSE : ICON_PLAY_ARROW);
  bool episode = pb.type == sp::ItemType::Episode;
  if (episode) lv_obj_add_flag(heart_btn, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_remove_flag(heart_btn, LV_OBJ_FLAG_HIDDEN);
  set_icon(heart_btn, ui_state().liked ? ICON_FAVORITE : ICON_FAVORITE_BORDER,
           ui_state().liked ? theme::kAccent : theme::kText);
  if (pb.device.supportsVolume) lv_obj_remove_state(volume_btn, LV_STATE_DISABLED);
  else lv_obj_add_state(volume_btn, LV_STATE_DISABLED);
  set_icon(volume_btn, ICON_VOLUME_UP, pb.device.supportsVolume ? theme::kText : 0x555555);
  lv_label_set_text(time_dur, ui_time(pb.durationMs).c_str());
  lv_slider_set_range(progress, 0, pb.durationMs ? int32_t(pb.durationMs / 1000) : 1);
}

void tick(lv_timer_t*) {
  if (!ui_state().playback.hasItem || dragging) return;
  uint32_t pos = clock_.positionAt(millis());
  lv_slider_set_value(progress, int32_t(pos / 1000), LV_ANIM_OFF);
  lv_label_set_text(time_pos, ui_time(pos).c_str());
}

void update_warning() {
  sp::TokenState t;
  t.authorizedAt = int64_t(storage::getU32(storage::kAuthAt));
  bool warn = t.authorizedAt && sp::loginExpiryWarning(t, int64_t(time(nullptr)));
  if (warn) lv_obj_remove_flag(warn_icon, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(warn_icon, LV_OBJ_FLAG_HIDDEN);
}

// ---- callbacks ----
void on_menu(lv_event_t*) { ui_drawer_open(); }
void on_prev(lv_event_t*) { send(CmdType::Prev); }
void on_next(lv_event_t*) { send(CmdType::Next); }
void on_like(lv_event_t*) { send(CmdType::ToggleLike); }
void on_shuffle(lv_event_t*) { send(CmdType::ToggleShuffle, ui_state().playback.shuffle ? 0 : 1); }
void on_repeat(lv_event_t*) { send(CmdType::CycleRepeat); }
void on_devices(lv_event_t*) { router_show(ScreenId::Devices); }

void on_play(lv_event_t*) {
  sp::Playback& pb = ui_state().playback;
  pb.isPlaying = !pb.isPlaying;  // optimistic
  clock_.setPlaying(pb.isPlaying, millis());
  lv_label_set_text(lv_obj_get_child(play_btn, 0), pb.isPlaying ? ICON_PAUSE : ICON_PLAY_ARROW);
  send(CmdType::PlayPause);
}

void on_progress(lv_event_t* e) {
  lv_event_code_t code = lv_event_get_code(e);
  if (code == LV_EVENT_PRESSED) dragging = true;
  if (code == LV_EVENT_VALUE_CHANGED && dragging)
    lv_label_set_text(time_pos, ui_time(uint32_t(lv_slider_get_value(progress)) * 1000).c_str());
  if (code == LV_EVENT_RELEASED) {
    dragging = false;
    uint32_t ms = uint32_t(lv_slider_get_value(progress)) * 1000;
    clock_.seekLocal(ms, millis());
    send(CmdType::Seek, int32_t(ms));
  }
}

void volume_hide(lv_timer_t*) {
  if (volume_pop) lv_obj_add_flag(volume_pop, LV_OBJ_FLAG_HIDDEN);
}

void on_volume_slider(lv_event_t* e) {
  lv_obj_t* s = lv_event_get_target_obj(e);
  lv_timer_reset(volume_timer);
  bool release = lv_event_get_code(e) == LV_EVENT_RELEASED;
  if (release || millis() - last_volume_send >= 300) {
    last_volume_send = millis();
    send(CmdType::SetVolume, lv_slider_get_value(s));
    ui_state().playback.device.volumePercent = int8_t(lv_slider_get_value(s));
  }
}

void on_volume(lv_event_t*) {
  if (!ui_state().playback.device.supportsVolume) return;
  if (!volume_pop) {
    volume_pop = lv_obj_create(scr);
    lv_obj_set_size(volume_pop, 180, 44);
    lv_obj_set_style_bg_color(volume_pop, lv_color_hex(theme::kPanel), 0);
    lv_obj_set_style_border_width(volume_pop, 0, 0);
    lv_obj_set_style_radius(volume_pop, 10, 0);
    lv_obj_align(volume_pop, LV_ALIGN_BOTTOM_RIGHT, -8, -62);
    lv_obj_t* s = lv_slider_create(volume_pop);
    lv_obj_set_width(s, 150);
    lv_obj_center(s);
    lv_slider_set_range(s, 0, 100);
    lv_obj_add_event_cb(s, on_volume_slider, LV_EVENT_VALUE_CHANGED, nullptr);
    lv_obj_add_event_cb(s, on_volume_slider, LV_EVENT_RELEASED, nullptr);
    volume_timer = lv_timer_create(volume_hide, 3000, nullptr);
  }
  int v = ui_state().playback.device.volumePercent;
  lv_slider_set_value(lv_obj_get_child(volume_pop, 0), v < 0 ? 50 : v, LV_ANIM_OFF);
  lv_obj_remove_flag(volume_pop, LV_OBJ_FLAG_HIDDEN);
  lv_timer_reset(volume_timer);
}

lv_obj_t* label_at(lv_obj_t* parent, int x, int y, int w, const lv_font_t* font, uint32_t color) {
  lv_obj_t* l = ui_label(parent, "", font, color);
  lv_obj_set_pos(l, x, y);
  lv_obj_set_width(l, w);
  lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
  ui_single_line(l);
  return l;
}
}  // namespace

lv_obj_t* now_playing_create(const RouteArg*) {
  scr = lv_obj_create(nullptr);
  lv_obj_set_style_bg_color(scr, lv_color_hex(theme::kBg), 0);
  lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
  main_panel = scr;

  cover = lv_image_create(scr);
  lv_image_set_src(cover, images_cover());
  lv_obj_set_pos(cover, 10, 10);
  lv_obj_set_size(cover, kCoverSize, kCoverSize);

  title = label_at(scr, 154, 10, 124, FONT_TITLE, theme::kText);
  lv_label_set_long_mode(title, LV_LABEL_LONG_MODE_SCROLL_CIRCULAR);
  artist = label_at(scr, 154, 38, 156, FONT_BODY, theme::kSub);
  album = label_at(scr, 154, 60, 156, FONT_SMALL, theme::kMuted);

  lv_obj_t* menu = ui_icon_button(scr, ICON_MENU, FONT_ICON, 28, on_menu);
  lv_obj_set_style_bg_color(menu, lv_color_hex(theme::kRaised), 0);
  lv_obj_set_style_bg_opa(menu, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(menu, 6, 0);
  lv_obj_set_pos(menu, 320 - 8 - 28, 8);
  warn_icon = ui_label(scr, ICON_WARNING, FONT_ICON, 0xffb020);
  lv_obj_set_pos(warn_icon, 320 - 8 - 28 - 26, 11);
  lv_obj_add_flag(warn_icon, LV_OBJ_FLAG_HIDDEN);

  lv_obj_t* dev = lv_obj_create(scr);
  lv_obj_remove_style_all(dev);
  lv_obj_set_pos(dev, 152, 84);
  lv_obj_set_size(dev, 160, 26);
  lv_obj_set_flex_flow(dev, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(dev, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(dev, 4, 0);
  lv_obj_add_flag(dev, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(dev, on_devices, LV_EVENT_CLICKED, nullptr);
  device_icon = ui_label(dev, ICON_DEVICES, FONT_ICON, theme::kMuted);
  device_name = ui_label(dev, "", FONT_SMALL, theme::kMuted);
  lv_label_set_long_mode(device_name, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_width(device_name, 130);
  ui_single_line(device_name);

  shuffle_btn = ui_icon_button(scr, ICON_SHUFFLE, FONT_ICON, 30, on_shuffle);
  lv_obj_set_pos(shuffle_btn, 150, 112);
  repeat_btn = ui_icon_button(scr, ICON_REPEAT, FONT_ICON, 30, on_repeat);
  lv_obj_set_pos(repeat_btn, 186, 112);

  progress = lv_slider_create(scr);
  lv_obj_set_pos(progress, 14, 150);
  lv_obj_set_size(progress, 292, 4);
  lv_obj_set_style_bg_color(progress, lv_color_hex(0x404040), LV_PART_MAIN);
  lv_obj_set_style_bg_color(progress, lv_color_hex(theme::kAccent), LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(progress, lv_color_hex(theme::kText), LV_PART_KNOB);
  lv_obj_set_style_pad_all(progress, 3, LV_PART_KNOB);
  lv_obj_set_ext_click_area(progress, 12);
  lv_obj_add_event_cb(progress, on_progress, LV_EVENT_ALL, nullptr);
  time_pos = label_at(scr, 10, 160, 60, FONT_SMALL, theme::kMuted);
  time_dur = label_at(scr, 250, 160, 60, FONT_SMALL, theme::kMuted);
  lv_obj_set_style_text_align(time_dur, LV_TEXT_ALIGN_RIGHT, 0);

  heart_btn = ui_icon_button(scr, ICON_FAVORITE_BORDER, FONT_ICON, 40, on_like);
  lv_obj_set_pos(heart_btn, 16, 186);
  lv_obj_t* prev = ui_icon_button(scr, ICON_SKIP_PREVIOUS, FONT_ICON_L, 44, on_prev);
  lv_obj_set_pos(prev, 76, 184);
  play_btn = ui_icon_button(scr, ICON_PLAY_ARROW, FONT_ICON_L, 50, on_play);
  lv_obj_set_style_bg_color(play_btn, lv_color_white(), 0);
  lv_obj_set_style_bg_opa(play_btn, LV_OPA_COVER, 0);
  lv_obj_set_style_text_color(lv_obj_get_child(play_btn, 0), lv_color_black(), 0);
  lv_obj_set_pos(play_btn, 135, 181);
  lv_obj_t* next = ui_icon_button(scr, ICON_SKIP_NEXT, FONT_ICON_L, 44, on_next);
  lv_obj_set_pos(next, 200, 184);
  volume_btn = ui_icon_button(scr, ICON_VOLUME_UP, FONT_ICON, 40, on_volume);
  lv_obj_set_pos(volume_btn, 264, 186);

  // Shown when nothing is playing.
  idle_panel = lv_obj_create(scr);
  lv_obj_remove_style_all(idle_panel);
  lv_obj_set_size(idle_panel, 320, 240);
  lv_obj_set_style_bg_opa(idle_panel, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(idle_panel, lv_color_hex(theme::kBg), 0);
  lv_obj_t* msg = ui_label(idle_panel, "沒有正在播放", FONT_CJK, theme::kText);
  lv_obj_align(msg, LV_ALIGN_CENTER, 0, -20);
  lv_obj_t* pick = ui_pill(idle_panel, ICON_DEVICES, "選擇裝置", true, on_devices);
  lv_obj_align(pick, LV_ALIGN_CENTER, 0, 20);
  lv_obj_t* idle_menu = ui_icon_button(idle_panel, ICON_MENU, FONT_ICON, 28, on_menu);
  lv_obj_set_pos(idle_menu, 320 - 8 - 28, 8);

  tick_timer = lv_timer_create(tick, 500, nullptr);
  refresh();
  update_warning();
  tick(nullptr);
  return scr;
}

void now_playing_on_event(Event& e) {
  if (e.type == EvtType::Playback) {
    const sp::Playback& pb = ui_state().playback;
    // An optimistic update (a = 1) carries the last poll's position, up to 3 s old: keep the
    // running clock instead of jumping back.
    if (e.a == 1) clock_.setPlaying(pb.isPlaying, millis());
    else clock_.sync(pb.progressMs, pb.durationMs, pb.isPlaying, millis());
  }
  if (!scr) return;  // not shown: create() refreshes from ui_state()
  switch (e.type) {
    case EvtType::Playback: {
      refresh();
      update_warning();
      break;
    }
    case EvtType::Liked: refresh(); break;
    case EvtType::Cover:
      if (e.a == 0) lv_obj_invalidate(cover);
      break;
    default: break;
  }
}

void now_playing_on_destroy() {
  // The router deletes the screen object; forget it and its timers.
  if (tick_timer) lv_timer_delete(tick_timer);
  if (volume_timer) lv_timer_delete(volume_timer);
  tick_timer = volume_timer = nullptr;
  volume_pop = nullptr;
  scr = cover = nullptr;
  dragging = false;
}

