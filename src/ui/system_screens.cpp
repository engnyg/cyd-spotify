// ⑦ Devices, ⑧ Settings, WiFi picker and Spotify login screens.
#include <Arduino.h>

#include <cstring>
#include <vector>

#include "app_config.h"
#include "hw/display.h"
#include "hw/touch_calib.h"
#include "icons.h"
#include "sys/storage.h"
#include "sys/wifi_mgr.h"
#include "token_state.h"
#include "ui.h"

namespace {
void on_menu(lv_event_t*) { ui_drawer_open(); }

lv_obj_t* base_screen() {
  lv_obj_t* scr = lv_obj_create(nullptr);
  lv_obj_set_style_bg_color(scr, lv_color_hex(theme::kBg), 0);
  lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
  return scr;
}

// ======================= ⑦ devices =======================
lv_obj_t* dev_list;
uint16_t dev_req = 0;
std::vector<std::string> dev_ids;

void dev_load() {
  Command c{};
  c.type = CmdType::LoadDevices;
  dev_req = ui_send(c);
}
void dev_on_refresh(lv_event_t*) { dev_load(); }

void dev_on_click(lv_event_t* e) {
  size_t i = size_t(intptr_t(lv_event_get_user_data(e)));
  if (i >= dev_ids.size()) return;
  Command c{};
  c.type = CmdType::Transfer;
  strlcpy(c.s1, dev_ids[i].c_str(), sizeof(c.s1));
  ui_send(c);
  router_home();
}

// ======================= ⑧ settings =======================
lv_obj_t* set_footer;

lv_obj_t* settings_row(lv_obj_t* list, const char* icon, const char* title, const char* sub, bool chevron) {
  sp::ListRow r;
  r.title = title;
  r.subtitle = sub ? sub : "";
  lv_obj_t* row = ui_list_row(list, r, nullptr, chevron ? ICON_CHEVRON_RIGHT : nullptr, 40);
  lv_obj_t* ic = ui_label(row, icon, FONT_ICON, theme::kText);
  lv_obj_move_to_index(ic, 0);
  return row;
}

void set_on_wifi_ok(lv_event_t*) {
  Command c{};
  c.type = CmdType::WifiForget;
  ui_send(c);
  router_show(ScreenId::WifiSetup);
}
void set_on_wifi(lv_event_t*) { ui_confirm("要更換 WiFi 嗎？目前的網路設定會被清除。", "更換", set_on_wifi_ok); }

void set_on_brightness(lv_event_t* e) {
  int v = lv_slider_get_value(lv_event_get_target_obj(e));
  display_set_brightness(uint8_t(v));
  if (lv_event_get_code(e) == LV_EVENT_RELEASED) storage::putU32(storage::kBrightness, uint32_t(v));
}

void set_on_calibrate(lv_event_t*) {
  touch_calib_run();
  lv_obj_invalidate(lv_screen_active());
}

void set_on_logout_ok(lv_event_t*) {
  Command c{};
  c.type = CmdType::Logout;
  ui_send(c);
}
void set_on_logout(lv_event_t*) { ui_confirm("要登出 Spotify 嗎？之後需要重新登入。", "登出", set_on_logout_ok); }

std::string footer_text() {
  std::string s = std::string("版本 ") + cfg::kFwVersion;
  sp::TokenState t;
  t.authorizedAt = int64_t(storage::getU32(storage::kAuthAt));
  if (t.authorizedAt) s += " · 登入將於 " + sp::formatDateTaipei(sp::loginExpiresAt(t)) + " 到期";
  if (!ui_state().loggedIn && !ui_state().portalUrl.empty()) s += "\n設定網頁：" + ui_state().portalUrl;
  return s;
}

// ======================= WiFi picker =======================
lv_obj_t *wifi_list, *wifi_status;
std::vector<WifiNetwork> networks;

void wifi_scan_now() {
  lv_label_set_text(wifi_status, "掃描中…");
  Command c{};
  c.type = CmdType::WifiScan;
  ui_send(c);
}
void wifi_on_rescan(lv_event_t*) { wifi_scan_now(); }

void wifi_on_click(lv_event_t* e) {
  size_t i = size_t(intptr_t(lv_event_get_user_data(e)));
  if (i >= networks.size()) return;
  if (networks[i].secure) {
    RouteArg a{};
    a.purpose = KeyboardPurpose::WifiPassword;
    strlcpy(a.text, networks[i].ssid.c_str(), sizeof(a.text));
    router_show(ScreenId::Keyboard, &a);
  } else {
    Command c{};
    c.type = CmdType::WifiConnect;
    strlcpy(c.s1, networks[i].ssid.c_str(), sizeof(c.s1));
    ui_send(c);
    lv_label_set_text(wifi_status, "連線中…");
  }
}

const char* signal_text(int rssi) { return rssi > -60 ? "訊號強" : rssi > -75 ? "訊號中等" : "訊號弱"; }

// ======================= login =======================
lv_obj_t *login_url, *login_qr;

void login_update() {
  std::string url = ui_state().portalUrl.empty() ? std::string("http://cyd.local") : ui_state().portalUrl;
  lv_label_set_text(login_url, url.c_str());
  lv_qrcode_update(login_qr, url.c_str(), uint32_t(url.size()));
}
}  // namespace

// ---------------- ⑦ ----------------
lv_obj_t* devices_create(const RouteArg*) {
  lv_obj_t* scr = base_screen();
  ui_top_bar(scr, ICON_MENU, "播放裝置", ICON_REFRESH, on_menu, dev_on_refresh);
  dev_list = ui_list(scr, 32, 150);
  lv_obj_t* hint = ui_label(scr, "看不到你的手機？在手機上打開 Spotify 隨便播一首，再按右上角重新整理", FONT_SMALL,
                            theme::kMuted);
  lv_obj_set_width(hint, 300);
  lv_label_set_long_mode(hint, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_pos(hint, 10, 190);
  lv_obj_t* l = ui_label(dev_list, "載入中…", FONT_BODY, theme::kMuted);
  lv_obj_set_style_pad_all(l, 12, 0);
  dev_load();
  return scr;
}

void devices_on_event(Event& e) {
  if (e.type != EvtType::Devices) return;
  auto* d = static_cast<DevicesEvt*>(e.payload);
  if (d->requestId != dev_req) return;
  lv_obj_clean(dev_list);
  dev_ids.clear();
  if (d->devices.empty()) {
    lv_obj_t* l = ui_label(dev_list, d->failed ? "載入失敗，按右上角重新整理" : "找不到裝置", FONT_BODY, theme::kMuted);
    lv_obj_set_style_pad_all(l, 12, 0);
  }
  for (const sp::Device& dev : d->devices) {
    sp::ListRow r;
    r.title = dev.name;
    r.subtitle = dev.isActive ? "播放中" : dev.isRestricted ? "無法遙控" : "";
    lv_obj_t* row = ui_list_row(dev_list, r, nullptr, dev.isActive ? ICON_CHECK : nullptr, 42);
    lv_obj_t* ic = ui_label(row, ui_device_icon(dev.type), FONT_ICON, theme::kText);
    lv_obj_move_to_index(ic, 0);
    uint32_t color = dev.isActive ? theme::kAccent : dev.isRestricted ? 0x555555 : theme::kText;
    lv_obj_set_style_text_color(row, lv_color_hex(color), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(lv_obj_get_child(row, 1), 0), lv_color_hex(color), 0);
    if (dev.isRestricted) lv_obj_remove_flag(row, LV_OBJ_FLAG_CLICKABLE);
    else lv_obj_add_event_cb(row, dev_on_click, LV_EVENT_CLICKED, reinterpret_cast<void*>(intptr_t(dev_ids.size())));
    dev_ids.push_back(dev.id);
  }
}

void devices_on_destroy() { dev_ids.clear(); }

// ---------------- ⑧ ----------------
lv_obj_t* settings_create(const RouteArg*) {
  lv_obj_t* scr = base_screen();
  ui_top_bar(scr, ICON_MENU, "設定", nullptr, on_menu, nullptr);
  lv_obj_t* list = ui_list(scr, 32, 172);
  std::string ssid = wifi_ssid();
  std::string wsub = ssid.empty() ? "未設定" : ssid + " · " + signal_text(wifi_rssi());
  lv_obj_t* w = settings_row(list, ICON_WIFI, "WiFi", wsub.c_str(), true);
  lv_obj_add_event_cb(w, set_on_wifi, LV_EVENT_CLICKED, nullptr);

  lv_obj_t* b = settings_row(list, ICON_BRIGHTNESS_HIGH, "亮度", nullptr, false);
  lv_obj_t* slider = lv_slider_create(lv_obj_get_child(b, 1));
  lv_obj_set_size(slider, 150, 6);
  lv_slider_set_range(slider, 10, 100);
  lv_slider_set_value(slider, int32_t(storage::getU32(storage::kBrightness, 80)), LV_ANIM_OFF);
  lv_obj_set_style_bg_color(slider, lv_color_hex(theme::kAccent), LV_PART_INDICATOR);
  lv_obj_add_event_cb(slider, set_on_brightness, LV_EVENT_VALUE_CHANGED, nullptr);
  lv_obj_add_event_cb(slider, set_on_brightness, LV_EVENT_RELEASED, nullptr);
  lv_obj_remove_flag(b, LV_OBJ_FLAG_CLICKABLE);

  lv_obj_t* t = settings_row(list, ICON_TOUCH_APP, "觸控校正", nullptr, true);
  lv_obj_add_event_cb(t, set_on_calibrate, LV_EVENT_CLICKED, nullptr);
  lv_obj_t* lo = settings_row(list, ICON_LOGOUT, "登出 Spotify", nullptr, false);
  lv_obj_add_event_cb(lo, set_on_logout, LV_EVENT_CLICKED, nullptr);

  set_footer = ui_label(scr, footer_text().c_str(), FONT_SMALL, theme::kMuted);
  lv_obj_set_width(set_footer, 300);
  lv_label_set_long_mode(set_footer, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_pos(set_footer, 10, 208);
  return scr;
}

void settings_on_event(Event& e) {
  if (e.type == EvtType::PortalInfo || e.type == EvtType::LoginOk) lv_label_set_text(set_footer, footer_text().c_str());
}

void settings_on_destroy() {}

// ---------------- WiFi picker ----------------
lv_obj_t* wifi_setup_create(const RouteArg*) {
  lv_obj_t* scr = base_screen();
  ui_top_bar(scr, nullptr, "選擇 WiFi", ICON_REFRESH, nullptr, wifi_on_rescan);
  wifi_status = ui_label(scr, "", FONT_SMALL, theme::kMuted);
  lv_obj_set_pos(wifi_status, 10, 36);
  wifi_list = ui_list(scr, 54, 186);
  networks.clear();
  wifi_scan_now();
  return scr;
}

void wifi_setup_on_event(Event& e) {
  if (e.type == EvtType::WifiScanDone) {
    networks = *static_cast<std::vector<WifiNetwork>*>(e.payload);
    lv_obj_clean(wifi_list);
    lv_label_set_text(wifi_status, networks.empty() ? "找不到網路，按右上角重新掃描" : "只會列出 2.4 GHz 網路");
    for (size_t i = 0; i < networks.size() && i < 20; ++i) {
      sp::ListRow r;
      r.title = networks[i].ssid;
      r.subtitle = signal_text(networks[i].rssi);
      lv_obj_t* row = ui_list_row(wifi_list, r, nullptr, networks[i].secure ? ICON_LOCK : nullptr);
      lv_obj_t* ic = ui_label(row, ICON_WIFI, FONT_ICON, theme::kText);
      lv_obj_move_to_index(ic, 0);
      lv_obj_add_event_cb(row, wifi_on_click, LV_EVENT_CLICKED, reinterpret_cast<void*>(intptr_t(i)));
    }
  } else if (e.type == EvtType::WifiResult) {
    if (e.a) {
      ui_toast("WiFi 已連線");
      router_home();
    } else {
      lv_label_set_text(wifi_status, e.payload ? static_cast<std::string*>(e.payload)->c_str() : "連線失敗");
    }
  }
}

void wifi_setup_on_destroy() { networks.clear(); }

// ---------------- login ----------------
lv_obj_t* login_create(const RouteArg* arg) {
  lv_obj_t* scr = base_screen();
  const char* title = arg && arg->text[0] ? arg->text : "登入 Spotify";
  lv_obj_t* t = ui_label(scr, title, FONT_TITLE, theme::kText);
  lv_obj_set_pos(t, 12, 10);
  lv_obj_t* steps = ui_label(scr,
                             "1. 手機或電腦連上同一個 WiFi\n2. 掃描右邊的 QR code，或打開下面的網址\n3. 照網頁的步驟登入",
                             FONT_SMALL, theme::kSub);
  lv_obj_set_width(steps, 170);
  lv_label_set_long_mode(steps, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_pos(steps, 12, 44);
  login_url = ui_label(scr, "", FONT_BODY, theme::kAccent);
  lv_obj_set_pos(login_url, 12, 170);
  lv_obj_t* alt = ui_label(scr, "也可以試試 http://cyd.local", FONT_SMALL, theme::kMuted);
  lv_obj_set_pos(alt, 12, 196);
  lv_obj_t* menu = ui_icon_button(scr, ICON_MENU, FONT_ICON, 28, on_menu);  // way out (e.g. change WiFi)
  lv_obj_set_pos(menu, 320 - 8 - 28, 6);
  login_qr = lv_qrcode_create(scr);
  lv_qrcode_set_size(login_qr, 116);
  lv_qrcode_set_dark_color(login_qr, lv_color_black());
  lv_qrcode_set_light_color(login_qr, lv_color_white());
  lv_obj_set_style_border_color(login_qr, lv_color_white(), 0);
  lv_obj_set_style_border_width(login_qr, 4, 0);
  lv_obj_set_pos(login_qr, 188, 44);
  login_update();
  return scr;
}

void login_on_event(Event& e) {
  if (e.type == EvtType::PortalInfo) login_update();
}

void login_on_destroy() {}
