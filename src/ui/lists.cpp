// ③ Library and ④ Detail (playlist / album / artist), with paging and thumbnails.
#include <Arduino.h>

#include <cstring>
#include <iterator>
#include <vector>

#include "app/images.h"
#include "icons.h"
#include "ui.h"

namespace {
constexpr size_t kMaxRows = 40;  // older rows are dropped (each row is ~0.4 KB of strings)

// Rows of a paged API list shown in a recycling VList, with "load more".
struct PagedList {
  VList view;
  std::vector<sp::ListRow> rows;  // rows held (the front may have been dropped)
  uint32_t loaded = 0;            // rows received in total (API offset of the next page)
  bool hasNext = false;
  bool loading = false;
  uint16_t req = 0;

  void reset() {
    rows.clear();
    loaded = 0;
    hasNext = false;
    loading = false;
    view.bind(&rows);
  }
  void message(const char* text, lv_event_cb_t onTap = nullptr) { view.message(text, onTap); }
  sp::ListRow* row(size_t index) { return index < rows.size() ? &rows[index] : nullptr; }
};

// Moves the page's rows in (the event is freed right after: no second copy on the heap).
void append_page(PagedList& pl, sp::Page& page) {
  pl.rows.insert(pl.rows.end(), std::make_move_iterator(page.rows.begin()), std::make_move_iterator(page.rows.end()));
  pl.loaded += uint32_t(page.rows.size());
  pl.hasNext = page.hasNext;
  pl.loading = false;
  size_t removed = 0;
  if (pl.rows.size() > kMaxRows) {
    removed = pl.rows.size() - kMaxRows;
    pl.rows.erase(pl.rows.begin(), pl.rows.begin() + long(removed));
  }
  pl.view.refresh(removed);
}

void play_uris_from(const PagedList& pl, size_t index) {
  auto* uris = new std::vector<std::string>();
  for (size_t i = index; i < pl.rows.size() && uris->size() < 50; ++i)
    if (pl.rows[i].type == sp::ItemType::Track || pl.rows[i].type == sp::ItemType::Episode)
      uris->push_back(pl.rows[i].uri);
  Command c{};
  c.type = CmdType::PlayUris;
  c.uris = uris;
  ui_send(c);
  router_home();
}

void queue_row(const sp::ListRow& r) {
  Command c{};
  c.type = CmdType::Queue;
  strlcpy(c.s1, r.uri.c_str(), sizeof(c.s1));
  ui_send(c);
}

void open_detail(const sp::ListRow& r) {
  RouteArg a{};
  a.type = r.type;
  strlcpy(a.id, r.id.c_str(), sizeof(a.id));
  strlcpy(a.text, r.title.c_str(), sizeof(a.text));
  router_show(ScreenId::Detail, &a);
}

void on_home(lv_event_t*) { router_home(); }
void on_menu(lv_event_t*) { ui_drawer_open(); }
void on_back(lv_event_t*) { router_back(); }

// ======================= ③ Library =======================
PagedList lib;
lv_obj_t* lib_chips = nullptr;
int lib_tab = 0;

void lib_load() {
  lib.reset();
  lib.message("載入中…");
  lib.loading = true;
  Command c{};
  c.type = CmdType::LoadLibrary;
  c.a = lib_tab;
  lib.req = ui_send(c);
}

void lib_on_tab(lv_event_t* e) {
  lib_tab = int(intptr_t(lv_event_get_user_data(e)));
  ui_chips_select(lib_chips, lib_tab);
  lib_load();
}

void lib_on_click(size_t idx) {
  sp::ListRow* r = lib.row(idx);
  if (!r) return;
  if (r->type == sp::ItemType::Playlist) open_detail(*r);
  else play_uris_from(lib, idx);
}

void lib_on_long(size_t idx) {
  sp::ListRow* r = lib.row(idx);
  if (r && r->type == sp::ItemType::Track) queue_row(*r);
}

void lib_on_scroll(lv_event_t*) {
  if (lib.hasNext && !lib.loading && lib.view.nearBottom()) {
    lib.loading = true;
    Command c{};
    c.type = CmdType::LoadMore;
    c.a = int32_t(lib_tab == 0 ? sp::PageKind::MyPlaylists : sp::PageKind::SavedTracks);
    c.c = int32_t(lib.loaded);
    lib.req = ui_send(c);
  }
}

// ======================= ④ Detail =======================
PagedList det;
RouteArg det_arg;
sp::DetailHeader det_header;
lv_obj_t *det_title, *det_sub, *det_thumb, *det_pills;

sp::PageKind det_kind() {
  return det_arg.type == sp::ItemType::Album    ? sp::PageKind::AlbumTracks
         : det_arg.type == sp::ItemType::Artist ? sp::PageKind::ArtistAlbums
                                                : sp::PageKind::PlaylistItems;
}

void det_play(bool shuffle) {
  if (det_header.uri.empty()) return;
  if (shuffle) {
    Command s{};
    s.type = CmdType::ToggleShuffle;
    s.a = 1;
    ui_send(s);
  }
  Command c{};
  c.type = CmdType::PlayContext;
  strlcpy(c.s1, det_header.uri.c_str(), sizeof(c.s1));
  ui_send(c);
  router_home();
}

void det_on_play(lv_event_t*) { det_play(false); }

void det_load() {
  det.reset();
  det.message("載入中…");
  det.loading = true;
  Command c{};
  c.type = CmdType::LoadDetail;
  c.a = int32_t(det_arg.type);
  strlcpy(c.s1, det_arg.id, sizeof(c.s1));
  det.req = ui_send(c);
}

void det_on_retry(lv_event_t*) { det_load(); }
void det_on_shuffle(lv_event_t*) { det_play(true); }

void det_on_click(size_t idx) {
  sp::ListRow* r = det.row(idx);
  if (!r) return;
  if (r->type == sp::ItemType::Album || r->type == sp::ItemType::Playlist) {
    open_detail(*r);
    return;
  }
  Command c{};
  c.type = CmdType::PlayContext;
  strlcpy(c.s1, det_header.uri.c_str(), sizeof(c.s1));
  strlcpy(c.s2, r->uri.c_str(), sizeof(c.s2));
  ui_send(c);
  router_home();
}

void det_on_long(size_t idx) {
  sp::ListRow* r = det.row(idx);
  if (r && (r->type == sp::ItemType::Track || r->type == sp::ItemType::Episode)) queue_row(*r);
}

void det_on_scroll(lv_event_t*) {
  if (det.hasNext && !det.loading && det.view.nearBottom()) {
    det.loading = true;
    Command c{};
    c.type = CmdType::LoadMore;
    c.a = int32_t(det_kind());
    strlcpy(c.s1, det_arg.id, sizeof(c.s1));
    c.c = int32_t(det.loaded);
    det.req = ui_send(c);
  }
}
}  // namespace

// ---------------- ③ ----------------
lv_obj_t* library_create(const RouteArg*) {
  lv_obj_t* scr = lv_obj_create(nullptr);
  lv_obj_set_style_bg_color(scr, lv_color_hex(theme::kBg), 0);
  lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
  ui_top_bar(scr, ICON_MENU, "資料庫", ICON_MUSIC_NOTE, on_menu, on_home);
  static const char* const tabs[] = {"歌單", "喜歡的歌", "最近播放"};
  lib_chips = ui_chips(scr, tabs, 3, lib_tab, lib_on_tab);
  lv_obj_set_pos(lib_chips, 0, 34);
  lib = PagedList{};
  VList::Options opt;
  opt.chevronForCollections = true;
  lib.view.create(scr, 62, 178, lib_on_click, lib_on_long, opt);
  lv_obj_add_event_cb(lib.view.box(), lib_on_scroll, LV_EVENT_SCROLL_END, nullptr);
  lib_load();
  return scr;
}

void lib_on_retry(lv_event_t*) { lib_load(); }

void library_on_event(Event& e) {
  if (e.type != EvtType::PageLoaded) return;
  auto* p = static_cast<PageEvt*>(e.payload);
  if (p->requestId != lib.req) return;
  if (p->failed) {
    lib.loading = false;  // a later scroll retries "load more"
    if (lib.rows.empty()) lib.message("載入失敗，點這裡重試", lib_on_retry);
    else ui_toast("載入失敗");
    return;
  }
  append_page(lib, p->page);
  if (lib.rows.empty()) lib.message(lib_tab == 0 ? "沒有歌單" : "沒有歌曲");
}

void library_on_destroy() {
  lib.view.detach();
  lib = PagedList{};
}

// ---------------- ④ ----------------
lv_obj_t* detail_create(const RouteArg* arg) {
  det_arg = arg ? *arg : RouteArg{};
  det_header = sp::DetailHeader{};
  lv_obj_t* scr = lv_obj_create(nullptr);
  lv_obj_set_style_bg_color(scr, lv_color_hex(theme::kBg), 0);
  lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
  ui_top_bar(scr, ICON_ARROW_BACK, det_arg.text, ICON_MUSIC_NOTE, on_back, on_home);

  lv_obj_t* head = lv_obj_create(scr);
  lv_obj_remove_style_all(head);
  lv_obj_set_pos(head, 0, 32);
  lv_obj_set_size(head, 320, 54);
  lv_obj_set_style_pad_hor(head, 8, 0);
  lv_obj_set_style_pad_column(head, 8, 0);
  lv_obj_set_flex_flow(head, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(head, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_border_side(head, LV_BORDER_SIDE_BOTTOM, 0);
  lv_obj_set_style_border_width(head, 1, 0);
  lv_obj_set_style_border_color(head, lv_color_hex(theme::kDivider), 0);
  det_thumb = lv_image_create(head);
  lv_obj_set_size(det_thumb, 30, 30);
  lv_obj_set_style_image_opa(det_thumb, LV_OPA_TRANSP, 0);
  lv_obj_t* col = lv_obj_create(head);
  lv_obj_remove_style_all(col);
  lv_obj_set_flex_grow(col, 1);
  lv_obj_set_height(col, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
  det_title = ui_label(col, det_arg.text, FONT_BODY, theme::kText);
  lv_label_set_long_mode(det_title, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_width(det_title, lv_pct(100));
  ui_single_line(det_title);
  det_sub = ui_label(col, "", FONT_SMALL, theme::kMuted);
  lv_label_set_long_mode(det_sub, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_width(det_sub, lv_pct(100));
  ui_single_line(det_sub);
  det_pills = lv_obj_create(head);
  lv_obj_remove_style_all(det_pills);
  lv_obj_set_size(det_pills, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(det_pills, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(det_pills, 4, 0);
  ui_pill(det_pills, ICON_PLAY_ARROW, "播放", true, det_on_play);
  if (det_arg.type != sp::ItemType::Artist) ui_pill(det_pills, ICON_SHUFFLE, nullptr, false, det_on_shuffle);

  det = PagedList{};
  VList::Options opt;
  opt.chevronForCollections = det_arg.type == sp::ItemType::Artist;
  opt.showDuration = det_arg.type != sp::ItemType::Artist;
  opt.thumbSlots = kHeaderThumbSlot;  // the header keeps the last slot
  det.view.create(scr, 86, 154, det_on_click, det_on_long, opt);
  lv_obj_add_event_cb(det.view.box(), det_on_scroll, LV_EVENT_SCROLL_END, nullptr);
  det_load();
  return scr;
}

void detail_on_event(Event& e) {
  if (e.type == EvtType::DetailLoaded) {
    auto* d = static_cast<DetailEvt*>(e.payload);
    if (d->requestId != det.req) return;
    if (d->failed) {
      det.loading = false;
      det.message("載入失敗，點這裡重試", det_on_retry);
      return;
    }
    det_header = d->header;
    lv_label_set_text(det_title, det_header.title.c_str());
    std::string sub = det_header.subtitle;
    if (det_header.total) sub += (sub.empty() ? "" : " · ") + std::to_string(det_header.total) + " 首";
    lv_label_set_text(det_sub, sub.c_str());
    if (!det_header.coverUrl.empty()) ui_thumb_request(det_thumb, det_header.coverUrl, kHeaderThumbSlot);
    if (!det_header.itemsReadable) {
      det.message("這個歌單只能整個播放");
      det.loading = false;
      return;
    }
    append_page(det, d->firstPage);
    if (det.rows.empty()) det.message("沒有內容");
  } else if (e.type == EvtType::PageLoaded) {
    auto* p = static_cast<PageEvt*>(e.payload);
    if (p->requestId != det.req) return;
    if (p->failed) {
      det.loading = false;
      ui_toast("載入失敗");
      return;
    }
    append_page(det, p->page);
  }
}

void detail_on_destroy() {
  det.view.detach();
  ui_thumb_clear(kHeaderThumbSlot);
  det = PagedList{};
}
