// VList: a recycling list (see ui.h). Only the rows on screen have widgets; scrolling re-binds
// the pooled widgets to other rows. The content height comes from an invisible spacer.
#include <Arduino.h>

#include <cstring>

#include "icons.h"
#include "ui.h"

namespace {
constexpr int kThumbX = 8, kThumb = 30, kTextX = 46, kPadR = 8;
constexpr int kChevronW = 22, kDurationW = 36;
constexpr size_t kNone = SIZE_MAX;

lv_style_t st_row, st_row_pressed, st_title, st_sub, st_icon, st_dur;

void styles_init() {
  static bool done = false;
  if (done) return;
  done = true;
  // Shared styles: per-widget local styles would allocate per row.
  lv_style_init(&st_row);
  lv_style_set_width(&st_row, 320);
  lv_style_set_border_side(&st_row, LV_BORDER_SIDE_BOTTOM);
  lv_style_set_border_width(&st_row, 1);
  lv_style_set_border_color(&st_row, lv_color_hex(0x1d1d1d));
  lv_style_init(&st_row_pressed);
  lv_style_set_bg_color(&st_row_pressed, lv_color_hex(theme::kRaised));
  lv_style_set_bg_opa(&st_row_pressed, LV_OPA_COVER);
  lv_style_init(&st_title);
  lv_style_set_text_font(&st_title, FONT_BODY);
  lv_style_set_text_color(&st_title, lv_color_hex(theme::kText));
  lv_style_init(&st_sub);
  lv_style_set_text_font(&st_sub, FONT_SMALL);
  lv_style_set_text_color(&st_sub, lv_color_hex(theme::kMuted));
  lv_style_init(&st_icon);
  lv_style_set_text_font(&st_icon, FONT_ICON);
  lv_style_set_text_color(&st_icon, lv_color_hex(theme::kMuted));
  lv_style_init(&st_dur);
  lv_style_set_text_font(&st_dur, FONT_SMALL);
  lv_style_set_text_color(&st_dur, lv_color_hex(theme::kMuted));
  lv_style_set_text_align(&st_dur, LV_TEXT_ALIGN_RIGHT);
}

lv_obj_t* text_label(lv_obj_t* parent, lv_style_t* st) {
  lv_obj_t* l = lv_label_create(parent);
  lv_obj_add_style(l, st, 0);
  lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
  lv_label_set_text_static(l, "");
  return l;
}

bool is_collection(sp::ItemType t) {
  return t == sp::ItemType::Playlist || t == sp::ItemType::Album || t == sp::ItemType::Artist;
}

// Children of a pooled row.
enum Child { kImg = 0, kTitle, kSub, kChevron, kDuration };
}  // namespace

void VList::create(lv_obj_t* parent, int y, int h, RowHandler onClick, RowHandler onLong, Options opt) {
  styles_init();
  *this = VList{};
  onClick_ = onClick;
  onLong_ = onLong;
  opt_ = opt;
  box_ = lv_obj_create(parent);
  lv_obj_remove_style_all(box_);
  lv_obj_set_pos(box_, 0, y);
  lv_obj_set_size(box_, 320, h);
  lv_obj_set_scroll_dir(box_, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(box_, LV_SCROLLBAR_MODE_ACTIVE);
  spacer_ = lv_obj_create(box_);
  lv_obj_remove_style_all(spacer_);
  lv_obj_set_size(spacer_, 1, 1);
  lv_obj_remove_flag(spacer_, LV_OBJ_FLAG_CLICKABLE);
  poolSize_ = (h - 1) / kRowH + 2;  // rows that can be on screen at once, partly scrolled
  if (poolSize_ > kMaxPool) poolSize_ = kMaxPool;
  for (auto& b : bound_) b = kNone;
  lv_obj_add_event_cb(box_, onScroll, LV_EVENT_SCROLL, this);
  lv_obj_add_event_cb(box_, onScrollEnd, LV_EVENT_SCROLL_END, this);
}

void VList::detach() {
  for (int k = 0; k < poolSize_ && k < opt_.thumbSlots; ++k) ui_thumb_clear(uint8_t(k));
  *this = VList{};
}

lv_obj_t* VList::makeRow(int k) {
  lv_obj_t* r = lv_obj_create(box_);
  lv_obj_remove_style_all(r);
  lv_obj_add_style(r, &st_row, 0);
  lv_obj_add_style(r, &st_row_pressed, LV_STATE_PRESSED);
  lv_obj_set_height(r, kRowH);
  lv_obj_remove_flag(r, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_t* img = lv_image_create(r);
  lv_obj_set_pos(img, kThumbX, (kRowH - kThumb) / 2);
  lv_obj_set_size(img, kThumb, kThumb);
  lv_obj_set_style_image_opa(img, LV_OPA_TRANSP, 0);
  text_label(r, &st_title);
  text_label(r, &st_sub);
  lv_obj_t* chev = lv_label_create(r);
  lv_obj_add_style(chev, &st_icon, 0);
  lv_label_set_text_static(chev, ICON_CHEVRON_RIGHT);
  lv_obj_set_pos(chev, 320 - kPadR - kChevronW, (kRowH - lv_font_get_line_height(FONT_ICON)) / 2);
  lv_obj_t* dur = lv_label_create(r);
  lv_obj_add_style(dur, &st_dur, 0);
  lv_obj_set_width(dur, kDurationW);
  lv_obj_set_pos(dur, 320 - kPadR - kDurationW, (kRowH - lv_font_get_line_height(FONT_SMALL)) / 2);
  lv_obj_add_event_cb(r, onRowClick, LV_EVENT_SHORT_CLICKED, this);
  lv_obj_add_event_cb(r, onRowLong, LV_EVENT_LONG_PRESSED, this);
  return r;
}

void VList::bindRow(int k, size_t index, bool requestThumb) {
  if (!pool_[k]) pool_[k] = makeRow(k);
  lv_obj_t* r = pool_[k];
  if (index == kNone || !rows_ || index >= rows_->size()) {
    lv_obj_set_hidden(r, true);
    bound_[k] = kNone;
    return;
  }
  const sp::ListRow& row = (*rows_)[index];
  lv_obj_set_hidden(r, false);
  lv_obj_set_y(r, int32_t(index) * kRowH);
  lv_obj_set_user_data(r, reinterpret_cast<void*>(uintptr_t(index)));
  bool rebound = bound_[k] != index;
  bound_[k] = index;

  lv_obj_t* img = lv_obj_get_child(r, kImg);
  bool thumb = !row.thumbUrl.empty() && k < opt_.thumbSlots;
  lv_obj_set_hidden(img, !thumb);
  if (thumb && (requestThumb || rebound)) {
    if (requestThumb) ui_thumb_request(img, row.thumbUrl, uint8_t(k));
    else ui_thumb_clear(uint8_t(k));  // scrolling: hide the old picture, load at scroll end
  }
  if (!rebound) return;

  bool chevron = opt_.chevronForCollections && is_collection(row.type);
  bool duration = !chevron && opt_.showDuration && row.durationMs;
  lv_obj_set_hidden(lv_obj_get_child(r, kChevron), !chevron);
  lv_obj_t* dur = lv_obj_get_child(r, kDuration);
  lv_obj_set_hidden(dur, !duration);
  if (duration) lv_label_set_text(dur, ui_time(row.durationMs).c_str());

  int x = thumb ? kTextX : kThumbX;
  int right = chevron ? kChevronW + 8 : duration ? kDurationW + 8 : 0;
  int w = 320 - x - kPadR - right;
  lv_obj_t* title = lv_obj_get_child(r, kTitle);
  lv_obj_t* sub = lv_obj_get_child(r, kSub);
  int th = lv_font_get_line_height(FONT_BODY), sh = lv_font_get_line_height(FONT_SMALL);
  lv_label_set_text(title, row.title.c_str());
  lv_obj_set_size(title, w, th);
  if (row.subtitle.empty()) {
    lv_obj_set_hidden(sub, true);
    lv_obj_set_pos(title, x, (kRowH - th) / 2);
  } else {
    lv_obj_set_hidden(sub, false);
    lv_label_set_text(sub, row.subtitle.c_str());
    lv_obj_set_size(sub, w, sh);
    int top = (kRowH - th - sh) / 2;
    lv_obj_set_pos(title, x, top);
    lv_obj_set_pos(sub, x, top + th);
  }
}

void VList::layout(bool loadThumbs) {
  if (!box_) return;
  size_t n = rows_ ? rows_->size() : 0;
  lv_obj_set_y(spacer_, n ? int32_t(n) * kRowH - 1 : 0);
  // Elastic over-scroll past either end must not unbind the rows still on screen.
  int32_t sy = lv_obj_get_scroll_y(box_);
  int32_t maxY = int32_t(n) * kRowH - lv_obj_get_height(box_);
  if (sy > maxY) sy = maxY;
  if (sy < 0) sy = 0;
  size_t first = size_t(sy / kRowH);
  // Keep a widget on its row when that row is still visible (no re-binding flicker).
  bool want[kMaxPool] = {};
  for (int k = 0; k < poolSize_; ++k) {
    size_t idx = bound_[k];
    if (idx != kNone && idx >= first && idx < first + size_t(poolSize_) && idx < n) want[idx - first] = true;
    else bound_[k] = kNone;
  }
  int k = 0;
  for (int i = 0; i < poolSize_; ++i) {
    size_t idx = first + size_t(i);
    if (want[i]) continue;
    while (k < poolSize_ && bound_[k] != kNone) ++k;
    if (k >= poolSize_) break;
    bindRow(k, idx < n ? idx : kNone, loadThumbs);
    if (idx >= n) bound_[k] = kNone;
    ++k;
  }
  for (; k < poolSize_; ++k)
    if (bound_[k] == kNone && pool_[k]) lv_obj_set_hidden(pool_[k], true);
  if (loadThumbs) requestThumbs();
}

void VList::requestThumbs() {
  if (!rows_) return;
  for (int k = 0; k < poolSize_ && k < opt_.thumbSlots; ++k) {
    size_t idx = bound_[k];
    if (idx == kNone || idx >= rows_->size() || !pool_[k]) continue;
    const std::string& url = (*rows_)[idx].thumbUrl;
    if (!url.empty()) ui_thumb_request(lv_obj_get_child(pool_[k], kImg), url, uint8_t(k));
  }
}

void VList::bind(const std::vector<sp::ListRow>* rows) {
  rows_ = rows;
  for (int k = 0; k < poolSize_; ++k) bound_[k] = kNone;
  if (box_) lv_obj_scroll_to_y(box_, 0, LV_ANIM_OFF);
  refresh();
}

void VList::refresh(size_t removedFront) {
  if (!box_) return;
  if (msg_) {
    lv_obj_delete(msg_);
    msg_ = nullptr;
  }
  if (removedFront) {
    // Bound indices shifted down; keep the same rows in view.
    for (int k = 0; k < poolSize_; ++k)
      bound_[k] = bound_[k] != kNone && bound_[k] >= removedFront ? bound_[k] - removedFront : kNone;
    for (int k = 0; k < poolSize_; ++k)
      if (bound_[k] != kNone && pool_[k]) {
        lv_obj_set_y(pool_[k], int32_t(bound_[k]) * kRowH);
        lv_obj_set_user_data(pool_[k], reinterpret_cast<void*>(uintptr_t(bound_[k])));
      }
    size_t n = rows_ ? rows_->size() : 0;
    lv_obj_set_y(spacer_, n ? int32_t(n) * kRowH - 1 : 0);
    lv_obj_update_layout(box_);
    lv_obj_scroll_to_y(box_, lv_obj_get_scroll_y(box_) - int32_t(removedFront) * kRowH, LV_ANIM_OFF);
  }
  lv_obj_update_layout(box_);
  layout(true);
}

void VList::message(const char* text, lv_event_cb_t onTap) {
  if (!box_) return;
  for (int k = 0; k < poolSize_; ++k) {
    bound_[k] = kNone;
    if (pool_[k]) lv_obj_set_hidden(pool_[k], true);
    if (k < opt_.thumbSlots) ui_thumb_clear(uint8_t(k));
  }
  lv_obj_set_y(spacer_, 0);
  lv_obj_scroll_to_y(box_, 0, LV_ANIM_OFF);
  if (msg_) lv_obj_delete(msg_);  // recreated: a tap handler must not pile up
  msg_ = lv_label_create(box_);
  lv_obj_add_style(msg_, &st_title, 0);
  lv_obj_set_style_text_color(msg_, lv_color_hex(theme::kMuted), 0);
  lv_obj_set_style_pad_all(msg_, 12, 0);
  lv_obj_set_width(msg_, 320);
  lv_label_set_long_mode(msg_, LV_LABEL_LONG_MODE_WRAP);
  lv_label_set_text(msg_, text);
  if (onTap) {
    lv_obj_add_flag(msg_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(msg_, onTap, LV_EVENT_CLICKED, nullptr);
  }
}

bool VList::nearBottom() const {
  return box_ && rows_ && !rows_->empty() && lv_obj_get_scroll_bottom(box_) < 80 &&
         ui_heap_free() > 2 * kUiHeapReserve;
}

void VList::onScroll(lv_event_t* e) {
  auto* v = static_cast<VList*>(lv_event_get_user_data(e));
  if (v->box_ && v->rows_ && !v->msg_) v->layout(false);
}

void VList::onScrollEnd(lv_event_t* e) {
  auto* v = static_cast<VList*>(lv_event_get_user_data(e));
  if (v->box_ && v->rows_ && !v->msg_) v->layout(true);
}

void VList::onRowClick(lv_event_t* e) {
  auto* v = static_cast<VList*>(lv_event_get_user_data(e));
  size_t idx = size_t(uintptr_t(lv_obj_get_user_data(lv_event_get_current_target_obj(e))));
  if (v->onClick_ && v->rows_ && idx < v->rows_->size()) v->onClick_(idx);
}

void VList::onRowLong(lv_event_t* e) {
  auto* v = static_cast<VList*>(lv_event_get_user_data(e));
  size_t idx = size_t(uintptr_t(lv_obj_get_user_data(lv_event_get_current_target_obj(e))));
  if (v->onLong_ && v->rows_ && idx < v->rows_->size()) v->onLong_(idx);
}
