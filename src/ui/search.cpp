// ⑤ Keyboard (Daqian Zhuyin phrase IME / QWERTY / 123) and ⑥ search results.
// The keyboard also types WiFi passwords (KeyboardPurpose::WifiPassword).
#include <Arduino.h>

#include <cstring>
#include <iterator>
#include <memory>
#include <vector>

#include "app/images.h"
#include "dict.h"
#include "engine.h"
#include "icons.h"
#include "ui.h"
#include "utf8.h"
#include "zhuyin_dict.h"

namespace {
// ======================= ⑤ keyboard =======================
enum class Mode { Zhuyin, English, Number };

// Button maps (LVGL keeps pointers: they must stay alive).
const char* const kZhuyin[] = {"ㄅ", "ㄉ", "ˇ", "ˋ", "ㄓ", "ˊ", "˙", "ㄚ", "ㄞ", "ㄢ", "ㄦ", "\n",
                               "ㄆ", "ㄊ", "ㄍ", "ㄐ", "ㄔ", "ㄗ", "ㄧ", "ㄛ", "ㄟ", "ㄣ", "刪除", "\n",
                               "ㄇ", "ㄋ", "ㄎ", "ㄑ", "ㄕ", "ㄘ", "ㄨ", "ㄜ", "ㄠ", "ㄤ", "清除", "\n",
                               "ㄈ", "ㄌ", "ㄏ", "ㄒ", "ㄖ", "ㄙ", "ㄩ", "ㄝ", "ㄡ", "ㄥ", "取消", "\n",
                               "中/英", "123", "一聲（空白）", "搜尋", ""};
const char* const kLower[] = {"q", "w", "e", "r", "t", "y", "u", "i", "o", "p", "\n",
                              "a", "s", "d", "f", "g", "h", "j", "k", "l", "\n",
                              "Aa", "z", "x", "c", "v", "b", "n", "m", "刪除", "\n",
                              "中/英", "123", "空白", "搜尋", ""};
const char* const kUpper[] = {"Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "\n",
                              "A", "S", "D", "F", "G", "H", "J", "K", "L", "\n",
                              "Aa", "Z", "X", "C", "V", "B", "N", "M", "刪除", "\n",
                              "中/英", "123", "空白", "搜尋", ""};
const char* const kNumber[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "\n",
                               "-", "_", ".", ",", "'", "&", "!", "?", "(", ")", "\n",
                               "/", ":", "#", "@", "+", "=", "*", "%", "刪除", "\n",
                               "中/英", "ABC", "空白", "搜尋", ""};
// Password variants: no Zhuyin, "連線" instead of "搜尋".
const char* const kPwLower[] = {"q", "w", "e", "r", "t", "y", "u", "i", "o", "p", "\n",
                                "a", "s", "d", "f", "g", "h", "j", "k", "l", "\n",
                                "Aa", "z", "x", "c", "v", "b", "n", "m", "刪除", "\n",
                                "取消", "123", "空白", "連線", ""};
const char* const kPwUpper[] = {"Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "\n",
                                "A", "S", "D", "F", "G", "H", "J", "K", "L", "\n",
                                "Aa", "Z", "X", "C", "V", "B", "N", "M", "刪除", "\n",
                                "取消", "123", "空白", "連線", ""};
const char* const kPwNumber[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "\n",
                                 "-", "_", ".", ",", "'", "&", "!", "?", "(", ")", "\n",
                                 "/", ":", "#", "@", "+", "=", "*", "%", "刪除", "\n",
                                 "取消", "ABC", "空白", "連線", ""};

zy::Dict& dict() {
  static zy::Dict d;
  static bool loaded = d.load(zhuyin_dict_blob, zhuyin_dict_blob_len);
  (void)loaded;
  return d;
}
std::unique_ptr<zy::Engine> engine;
std::string last_query;
std::string password;

KeyboardPurpose kb_purpose;
std::string kb_ssid;
Mode mode = Mode::Zhuyin;
bool upper = false;
lv_obj_t *kb_btnm, *kb_text, *kb_pending, *kb_cands;

void set_map() {
  const char* const* map;
  bool pw = kb_purpose == KeyboardPurpose::WifiPassword;
  if (mode == Mode::Zhuyin) map = kZhuyin;
  else if (mode == Mode::Number) map = pw ? kPwNumber : kNumber;
  else map = pw ? (upper ? kPwUpper : kPwLower) : (upper ? kUpper : kLower);
  lv_buttonmatrix_set_map(kb_btnm, map);
  // Widths: letters 2, wide keys 3, last row by hand.
  uint32_t id = 0;
  for (const char* const* p = map; **p; ++p) {
    if (!strcmp(*p, "\n")) continue;
    uint32_t w = 2;
    if (!strcmp(*p, "刪除") || !strcmp(*p, "清除") || !strcmp(*p, "取消") || !strcmp(*p, "Aa")) w = 3;
    if (!strcmp(*p, "中/英")) w = 3;
    if (!strcmp(*p, "123") || !strcmp(*p, "ABC")) w = 2;
    if (!strcmp(*p, "一聲（空白）") || !strcmp(*p, "空白")) w = 6;
    if (!strcmp(*p, "搜尋") || !strcmp(*p, "連線")) w = 4;
    lv_buttonmatrix_set_button_width(kb_btnm, id, w);
    if (!strcmp(*p, "搜尋") || !strcmp(*p, "連線"))
      lv_buttonmatrix_set_button_ctrl(kb_btnm, id, LV_BUTTONMATRIX_CTRL_CHECKED);
    ++id;
  }
}

void on_candidate(lv_event_t* e);

void refresh_text() {
  if (kb_purpose == KeyboardPurpose::WifiPassword) {
    lv_label_set_text(kb_text, password.c_str());
    lv_label_set_text(kb_pending, "");
    lv_obj_clean(kb_cands);
    return;
  }
  lv_label_set_text(kb_text, engine->committed().c_str());
  lv_label_set_text(kb_pending, engine->pending().c_str());
  lv_obj_clean(kb_cands);
  const auto& cands = engine->candidates();
  for (size_t i = 0; i < cands.size() && i < 40; ++i) {
    lv_obj_t* b = lv_button_create(kb_cands);
    lv_obj_remove_style_all(b);
    lv_obj_set_size(b, LV_SIZE_CONTENT, 24);
    lv_obj_set_style_pad_hor(b, 7, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(theme::kRaised), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, LV_STATE_PRESSED);
    lv_obj_t* l = ui_label(b, cands[i].text.c_str(), FONT_CJK, i == 0 ? theme::kAccent : theme::kText);
    lv_obj_center(l);
    lv_obj_add_event_cb(b, on_candidate, LV_EVENT_CLICKED, reinterpret_cast<void*>(intptr_t(i)));
  }
  lv_obj_scroll_to_x(kb_cands, 0, LV_ANIM_OFF);
}

void on_candidate(lv_event_t* e) {
  engine->choose(size_t(intptr_t(lv_event_get_user_data(e))));
  refresh_text();
}

void submit() {
  if (kb_purpose == KeyboardPurpose::WifiPassword) {
    Command c{};
    c.type = CmdType::WifiConnect;
    strlcpy(c.s1, kb_ssid.c_str(), sizeof(c.s1));
    strlcpy(c.s2, password.c_str(), sizeof(c.s2));
    ui_send(c);
    ui_toast("連線中…");
    return;
  }
  // Commit whatever Zhuyin is still pending (first candidates).
  for (int guard = 0; engine->hasPending() && guard < 16; ++guard) {
    if (engine->candidates().empty()) engine->pressSpace();
    if (!engine->candidates().empty()) engine->choose(0);
    else break;
  }
  std::string q = engine->committed();
  while (!q.empty() && q.back() == ' ') q.pop_back();
  while (!q.empty() && q.front() == ' ') q.erase(0, 1);
  if (q.empty()) return;
  last_query = q;
  RouteArg a{};
  strlcpy(a.text, q.c_str(), sizeof(a.text));
  router_show(ScreenId::Search, &a);
}

void on_key(lv_event_t* e) {
  lv_obj_t* m = lv_event_get_target_obj(e);
  uint32_t id = lv_buttonmatrix_get_selected_button(m);
  if (id == LV_BUTTONMATRIX_BUTTON_NONE) return;
  const char* t = lv_buttonmatrix_get_button_text(m, id);
  if (!t) return;
  bool pw = kb_purpose == KeyboardPurpose::WifiPassword;
  std::string k = t;
  if (k == "刪除") {
    if (pw) {
      if (!password.empty()) password.pop_back();
    } else {
      engine->backspace();
    }
  } else if (k == "清除") {
    engine->clearAll();
  } else if (k == "取消") {
    router_back();
    return;
  } else if (k == "中/英") {
    mode = mode == Mode::Zhuyin ? Mode::English : Mode::Zhuyin;
    set_map();
  } else if (k == "123") {
    mode = Mode::Number;
    set_map();
  } else if (k == "ABC") {
    mode = Mode::English;
    set_map();
  } else if (k == "Aa") {
    upper = !upper;
    set_map();
  } else if (k == "一聲（空白）") {
    engine->pressSpace();
  } else if (k == "空白") {
    if (pw) password += ' ';
    else engine->insertText(" ");
  } else if (k == "搜尋" || k == "連線") {
    submit();
    return;
  } else if (mode == Mode::Zhuyin) {
    const char* p = t;
    uint32_t cp;
    if (sp::utf8_next(p, cp)) engine->pressSymbol(char32_t(cp));
  } else {
    if (pw) password += k;
    else engine->insertText(k);
  }
  refresh_text();
}

// ======================= ⑥ search results =======================
const char* const kSearchTabs[] = {"歌曲", "歌手", "專輯", "歌單"};
const sp::ItemType kSearchTypes[] = {sp::ItemType::Track, sp::ItemType::Artist, sp::ItemType::Album,
                                     sp::ItemType::Playlist};
std::string s_query;
uint16_t s_req = 0;
bool s_failed = false;
bool s_loading = false;
int s_tab = 0;
sp::SearchResults s_results;
VList s_view;
lv_obj_t* s_chips;

sp::Page& s_page(int tab) {
  switch (tab) {
    case 1: return s_results.artists;
    case 2: return s_results.albums;
    case 3: return s_results.playlists;
    default: return s_results.tracks;
  }
}

void s_on_retry(lv_event_t*);

void s_render() {
  const sp::Page& p = s_page(s_tab);
  if (p.rows.empty()) {
    s_view.message(s_loading ? "搜尋中…" : s_failed ? "搜尋失敗，點這裡重試" : "沒有結果",
                   s_failed ? s_on_retry : nullptr);
    return;
  }
  s_view.bind(&p.rows);
}

void s_on_tab(lv_event_t* e) {
  s_tab = int(intptr_t(lv_event_get_user_data(e)));
  ui_chips_select(s_chips, s_tab);
  s_render();
}

void s_on_click(size_t i) {
  const sp::Page& p = s_page(s_tab);
  if (i >= p.rows.size()) return;
  const sp::ListRow& r = p.rows[i];
  if (r.type == sp::ItemType::Track) {
    Command c{};
    c.type = CmdType::PlayUris;
    c.uris = new std::vector<std::string>{r.uri};
    ui_send(c);
    router_home();
    return;
  }
  RouteArg a{};
  a.type = r.type;
  strlcpy(a.id, r.id.c_str(), sizeof(a.id));
  strlcpy(a.text, r.title.c_str(), sizeof(a.text));
  router_show(ScreenId::Detail, &a);
}

void s_on_scroll(lv_event_t*) {
  sp::Page& p = s_page(s_tab);
  if (!p.hasNext || s_loading || !s_view.nearBottom() || p.rows.size() >= 40) return;
  s_loading = true;
  Command c{};
  c.type = CmdType::SearchMore;
  c.a = int32_t(kSearchTypes[s_tab]);
  c.c = int32_t(p.rows.size());
  strlcpy(c.s2, s_query.c_str(), sizeof(c.s2));
  s_req = ui_send(c);
}

void s_send_search() {
  s_loading = true;
  s_failed = false;
  Command c{};
  c.type = CmdType::Search;
  strlcpy(c.s2, s_query.c_str(), sizeof(c.s2));
  s_req = ui_send(c);
}

void s_on_retry(lv_event_t*) {
  s_send_search();
  s_render();
}

void s_on_field(lv_event_t*) { router_back(); }  // the keyboard is under us in the stack
void s_on_back(lv_event_t*) { router_back(); }
void s_on_home(lv_event_t*) { router_home(); }
}  // namespace

// ---------------- ⑤ ----------------
lv_obj_t* keyboard_create(const RouteArg* arg) {
  kb_purpose = arg ? arg->purpose : KeyboardPurpose::Search;
  kb_ssid = arg ? arg->text : "";
  if (!engine) engine.reset(new zy::Engine(dict()));
  if (kb_purpose == KeyboardPurpose::Search) {
    engine->setText(last_query);
    mode = Mode::Zhuyin;
  } else {
    password.clear();
    mode = Mode::English;
  }
  upper = false;

  lv_obj_t* scr = lv_obj_create(nullptr);
  lv_obj_set_style_bg_color(scr, lv_color_hex(theme::kBg), 0);
  lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

  lv_obj_t* box = lv_obj_create(scr);
  lv_obj_remove_style_all(box);
  lv_obj_set_pos(box, 4, 3);
  lv_obj_set_size(box, 312, 26);
  lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(box, lv_color_hex(theme::kRaised), 0);
  lv_obj_set_style_radius(box, 4, 0);
  lv_obj_set_style_pad_hor(box, 6, 0);
  lv_obj_set_style_pad_column(box, 2, 0);
  lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(box, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE);
  bool pw = kb_purpose == KeyboardPurpose::WifiPassword;
  ui_label(box, pw ? ICON_LOCK : ICON_SEARCH, FONT_ICON, theme::kMuted);
  if (pw) ui_label(box, (kb_ssid + "：").c_str(), FONT_SMALL, theme::kMuted);
  kb_text = ui_label(box, "", FONT_BODY, theme::kText);
  kb_pending = ui_label(box, "", FONT_BODY, theme::kAccent);
  lv_obj_set_style_text_decor(kb_pending, LV_TEXT_DECOR_UNDERLINE, 0);
  ui_label(box, "|", FONT_BODY, theme::kAccent);

  kb_cands = lv_obj_create(scr);
  lv_obj_remove_style_all(kb_cands);
  lv_obj_set_pos(kb_cands, 0, 31);
  lv_obj_set_size(kb_cands, 320, 26);
  lv_obj_set_style_bg_opa(kb_cands, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(kb_cands, lv_color_hex(0x181818), 0);
  lv_obj_set_flex_flow(kb_cands, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(kb_cands, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_scroll_dir(kb_cands, LV_DIR_HOR);
  lv_obj_set_scrollbar_mode(kb_cands, LV_SCROLLBAR_MODE_OFF);

  kb_btnm = lv_buttonmatrix_create(scr);
  lv_obj_set_pos(kb_btnm, 0, 58);
  lv_obj_set_size(kb_btnm, 320, 182);
  lv_obj_set_style_pad_all(kb_btnm, 2, 0);
  lv_obj_set_style_pad_gap(kb_btnm, 2, 0);
  lv_obj_set_style_bg_color(kb_btnm, lv_color_hex(0x1b1b1b), 0);
  lv_obj_set_style_border_width(kb_btnm, 0, 0);
  lv_obj_set_style_radius(kb_btnm, 0, 0);
  lv_obj_set_style_bg_color(kb_btnm, lv_color_hex(theme::kKey), LV_PART_ITEMS);
  lv_obj_set_style_text_color(kb_btnm, lv_color_hex(theme::kText), LV_PART_ITEMS);
  lv_obj_set_style_text_font(kb_btnm, FONT_CJK, LV_PART_ITEMS);
  lv_obj_set_style_radius(kb_btnm, 3, LV_PART_ITEMS);
  lv_obj_set_style_bg_color(kb_btnm, lv_color_hex(theme::kAccent), LV_PART_ITEMS | LV_STATE_CHECKED);
  lv_obj_set_style_text_color(kb_btnm, lv_color_black(), LV_PART_ITEMS | LV_STATE_CHECKED);
  lv_obj_add_event_cb(kb_btnm, on_key, LV_EVENT_VALUE_CHANGED, nullptr);
  set_map();
  refresh_text();
  return scr;
}

void keyboard_on_event(Event& e) {
  if (e.type != EvtType::WifiResult) return;
  if (e.a) {
    ui_toast("WiFi 已連線");
    router_home();
  } else {
    ui_toast(e.payload ? *static_cast<std::string*>(e.payload) : std::string("連線失敗"));
  }
}

void keyboard_on_destroy() {}

// ---------------- ⑥ ----------------
lv_obj_t* search_create(const RouteArg* arg) {
  s_query = arg ? arg->text : "";
  s_results = sp::SearchResults{};
  s_tab = 0;
  lv_obj_t* scr = lv_obj_create(nullptr);
  lv_obj_set_style_bg_color(scr, lv_color_hex(theme::kBg), 0);
  lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

  lv_obj_t* bar = ui_top_bar(scr, ICON_ARROW_BACK, nullptr, ICON_MUSIC_NOTE, s_on_back, s_on_home);
  lv_obj_t* field = lv_obj_create(bar);
  lv_obj_remove_style_all(field);
  lv_obj_set_pos(field, 38, 4);
  lv_obj_set_size(field, 244, 24);
  lv_obj_set_style_bg_opa(field, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(field, lv_color_hex(theme::kRaised), 0);
  lv_obj_set_style_radius(field, 4, 0);
  lv_obj_set_style_pad_hor(field, 6, 0);
  lv_obj_set_flex_flow(field, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(field, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_add_flag(field, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(field, s_on_field, LV_EVENT_CLICKED, nullptr);
  ui_label(field, ICON_SEARCH, FONT_ICON, theme::kMuted);
  lv_obj_t* q = ui_label(field, s_query.c_str(), FONT_BODY, theme::kText);
  lv_label_set_long_mode(q, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_width(q, 200);
  ui_single_line(q);

  s_chips = ui_chips(scr, kSearchTabs, 4, 0, s_on_tab);
  lv_obj_set_pos(s_chips, 0, 34);
  VList::Options opt;
  opt.chevronForCollections = true;
  s_view.create(scr, 62, 178, s_on_click, nullptr, opt);
  lv_obj_add_event_cb(s_view.box(), s_on_scroll, LV_EVENT_SCROLL_END, nullptr);
  s_send_search();
  s_render();
  return scr;
}

void search_on_event(Event& e) {
  if (e.type == EvtType::SearchLoaded) {
    auto* s = static_cast<SearchEvt*>(e.payload);
    if (s->requestId != s_req) return;
    s_loading = false;
    s_failed = s->failed;
    if (!s->failed) s_results = std::move(s->results);
    s_render();
  } else if (e.type == EvtType::PageLoaded) {
    auto* p = static_cast<PageEvt*>(e.payload);
    if (p->requestId != s_req) return;
    s_loading = false;
    if (p->failed) {
      ui_toast("載入失敗");
      return;
    }
    // Append to the tab the request was made for, even if the user switched tabs meanwhile.
    int tab = p->kind == sp::PageKind::SearchArtists ? 1
              : p->kind == sp::PageKind::SearchAlbums ? 2
              : p->kind == sp::PageKind::SearchPlaylists ? 3
                                                         : 0;
    sp::Page& page = s_page(tab);
    size_t from = page.rows.size();
    page.rows.insert(page.rows.end(), std::make_move_iterator(p->page.rows.begin()),
                     std::make_move_iterator(p->page.rows.end()));
    page.hasNext = p->page.hasNext;
    if (tab == s_tab) {
      if (from == 0) s_render();
      else s_view.refresh();
    }
  }
}

void search_on_destroy() {
  s_view.detach();
  s_results = sp::SearchResults{};
}
