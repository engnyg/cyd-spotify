#include "images.h"

#include <Arduino.h>

#include <cstring>

#include <esp_heap_caps.h>

#include "sys/https.h"

// LVGL decoder internals (lv_image_decoder_dsc_t, lv_draw_buf_t): needed by a custom decoder.
#include <lvgl_private.h>

extern "C" {
#include "tjpgd.h"
}

namespace {
// Pixel buffers live in the ESP32's IRAM heap when it has room: ~55 KB that only takes aligned
// 32-bit loads/stores and would otherwise sit unused, while the byte-addressable heap is what
// WiFi, TLS and LVGL run short of. All pixel access therefore goes through px_put()/px_row(),
// and LVGL reads them through iram_decoder (below), one row at a time.
uint16_t* cover_px = nullptr;
uint16_t* thumb_px[kThumbSlots] = {};
lv_image_dsc_t cover_dsc;
lv_image_dsc_t thumb_dsc[kThumbSlots];
alignas(4) uint8_t jd_pool[4096];

uint16_t* alloc_px(size_t bytes) {
  // MALLOC_CAP_32BIT prefers the IRAM-only region; fall back to ordinary heap.
  void* p = heap_caps_malloc(bytes, MALLOC_CAP_32BIT);
  if (!p) p = heap_caps_malloc(bytes, MALLOC_CAP_8BIT);
  return static_cast<uint16_t*>(p);
}

// One pixel, by 32-bit read-modify-write (IRAM faults on 16-bit stores).
inline void px_put(uint16_t* base, size_t idx, uint16_t v) {
  volatile uint32_t* w = reinterpret_cast<volatile uint32_t*>(base) + (idx >> 1);
  uint32_t old = *w;
  *w = (idx & 1) ? (old & 0x0000ffffu) | (uint32_t(v) << 16) : (old & 0xffff0000u) | v;
}

void px_fill(uint16_t* base, size_t count, uint16_t v) {
  volatile uint32_t* w = reinterpret_cast<volatile uint32_t*>(base);
  uint32_t both = uint32_t(v) | (uint32_t(v) << 16);
  for (size_t i = 0; i < count / 2; ++i) w[i] = both;
}

// Copies pixels [x, x + n) of a row into ordinary memory with 32-bit reads.
void px_row(const uint16_t* row, int x, int n, uint16_t* out) {
  const volatile uint32_t* w = reinterpret_cast<const volatile uint32_t*>(row);
  for (int i = 0; i < n; ++i) {
    uint32_t v = w[(x + i) >> 1];
    out[i] = uint16_t(((x + i) & 1) ? v >> 16 : v & 0xffff);
  }
}

void init_dsc(lv_image_dsc_t& d, uint16_t* px, int size) {
  memset(&d, 0, sizeof(d));
  d.header.magic = LV_IMAGE_HEADER_MAGIC;
  d.header.cf = LV_COLOR_FORMAT_RGB565;
  d.header.w = size;
  d.header.h = size;
  d.header.stride = size * 2;
  d.data_size = size * size * 2;
  d.data = reinterpret_cast<const uint8_t*>(px);
}

bool is_ours(const void* src) {
  if (src == &cover_dsc) return true;
  for (const auto& d : thumb_dsc)
    if (src == &d) return true;
  return false;
}

// ---- LVGL decoder for our pixel buffers: serves one row at a time (BMP decoder pattern) ----
lv_result_t dec_info(lv_image_decoder_t*, lv_image_decoder_dsc_t* dsc, lv_image_header_t* header) {
  if (dsc->src_type != LV_IMAGE_SRC_VARIABLE || !is_ours(dsc->src)) return LV_RESULT_INVALID;
  *header = static_cast<const lv_image_dsc_t*>(dsc->src)->header;
  return LV_RESULT_OK;
}

lv_result_t dec_open(lv_image_decoder_t*, lv_image_decoder_dsc_t* dsc) {
  if (dsc->src_type != LV_IMAGE_SRC_VARIABLE || !is_ours(dsc->src)) return LV_RESULT_INVALID;
  if (!static_cast<const lv_image_dsc_t*>(dsc->src)->data) return LV_RESULT_INVALID;
  dsc->decoded = nullptr;  // drawn piecewise through dec_get_area
  return LV_RESULT_OK;
}

lv_result_t dec_get_area(lv_image_decoder_t*, lv_image_decoder_dsc_t* dsc, const lv_area_t* full_area,
                         lv_area_t* decoded_area) {
  auto* img = static_cast<const lv_image_dsc_t*>(dsc->src);
  auto* buf = const_cast<lv_draw_buf_t*>(dsc->decoded);
  int32_t w = lv_area_get_width(full_area);
  if (decoded_area->y1 == LV_COORD_MIN) {
    *decoded_area = *full_area;
    decoded_area->y2 = decoded_area->y1;
    if (buf) lv_draw_buf_destroy(buf);
    buf = lv_draw_buf_create(uint32_t(w), 1, LV_COLOR_FORMAT_RGB565, LV_STRIDE_AUTO);
    dsc->decoded = buf;
    if (!buf) return LV_RESULT_INVALID;
  } else {
    decoded_area->y1++;
    decoded_area->y2++;
  }
  if (decoded_area->y1 > full_area->y2) return LV_RESULT_INVALID;
  const auto* px = reinterpret_cast<const uint16_t*>(img->data);
  px_row(px + size_t(decoded_area->y1) * img->header.w, decoded_area->x1, w, reinterpret_cast<uint16_t*>(buf->data));
  return LV_RESULT_OK;
}

void dec_close(lv_image_decoder_t*, lv_image_decoder_dsc_t* dsc) {
  if (dsc->decoded) lv_draw_buf_destroy(const_cast<lv_draw_buf_t*>(dsc->decoded));
  dsc->decoded = nullptr;
}

void decoder_init() {
  static bool done = false;
  if (done) return;
  done = true;
  lv_image_decoder_t* d = lv_image_decoder_create();  // inserted first: asked before the built-ins
  lv_image_decoder_set_info_cb(d, dec_info);
  lv_image_decoder_set_open_cb(d, dec_open);
  lv_image_decoder_set_get_area_cb(d, dec_get_area);
  lv_image_decoder_set_close_cb(d, dec_close);
}

struct DecodeCtx {
  Stream* in;
  uint16_t* dst;
  int size;              // target square size
  int scaledW, scaledH;  // decoded size after TJpgDec's 1/2^n scaling
};

size_t in_func(JDEC* jd, uint8_t* buf, size_t len) {
  auto* ctx = static_cast<DecodeCtx*>(jd->device);
  if (buf) return ctx->in->readBytes(reinterpret_cast<char*>(buf), len);
  // Skip len bytes.
  uint8_t tmp[64];
  size_t skipped = 0;
  while (skipped < len) {
    size_t n = len - skipped < sizeof(tmp) ? len - skipped : sizeof(tmp);
    size_t r = ctx->in->readBytes(reinterpret_cast<char*>(tmp), n);
    if (!r) break;
    skipped += r;
  }
  return skipped;
}

int out_func(JDEC* jd, void* bitmap, JRECT* rect) {
  auto* ctx = static_cast<DecodeCtx*>(jd->device);
  const uint16_t* src = static_cast<const uint16_t*>(bitmap);
  const int rw = rect->right - rect->left + 1;
  // Nearest-neighbour fit of the whole decoded image into size x size (covers are square).
  for (int y = rect->top; y <= rect->bottom; ++y) {
    int dy = y * ctx->size / ctx->scaledH;
    if (dy >= ctx->size) continue;
    for (int x = rect->left; x <= rect->right; ++x) {
      int dx = x * ctx->size / ctx->scaledW;
      if (dx >= ctx->size) continue;
      px_put(ctx->dst, size_t(dy) * ctx->size + dx, src[(y - rect->top) * rw + (x - rect->left)]);
    }
  }
  return 1;
}

class JpegSink : public ResponseSink {
 public:
  JpegSink(uint16_t* dst, int size) : dst_(dst), size_(size) {}
  bool ok = false;
  void onBody(int status, Stream& body) override {
    if (status != 200) return;
    DecodeCtx ctx{&body, dst_, size_, 1, 1};
    JDEC jd;
    JRESULT r = jd_prepare(&jd, in_func, jd_pool, sizeof(jd_pool), &ctx);
    if (r != JDR_OK) {
      Serial.printf("[img] jd_prepare failed: %d\n", r);
      return;
    }
    uint8_t scale = 0;
    // LVGL's TJpgDec has no 1/8 (DC-only) path, so scale at most 1/4.
    while (scale < 2 && (jd.width >> (scale + 1)) >= unsigned(size_) && (jd.height >> (scale + 1)) >= unsigned(size_))
      ++scale;
    ctx.scaledW = int(jd.width >> scale) > 0 ? int(jd.width >> scale) : 1;
    ctx.scaledH = int(jd.height >> scale) > 0 ? int(jd.height >> scale) : 1;
    r = jd_decomp(&jd, out_func, scale);
    if (r != JDR_OK) {
      Serial.printf("[img] jd_decomp failed: %d\n", r);
      return;
    }
    ok = true;
  }

 private:
  uint16_t* dst_;
  int size_;
};

Https img_http(false);  // plain HTTP, separate from the API's TLS connection

// "http(s)://host/path" -> host, path.
bool split_url(const char* url, char* host, size_t hostLen, const char** path) {
  const char* p = strstr(url, "://");
  if (!p) return false;
  p += 3;
  const char* slash = strchr(p, '/');
  if (!slash) return false;
  size_t n = size_t(slash - p);
  if (n >= hostLen) return false;
  memcpy(host, p, n);
  host[n] = 0;
  *path = slash;
  return true;
}

bool load(const char* url, uint16_t* dst, int size) {
  char host[48];
  const char* path;
  if (!split_url(url, host, sizeof(host), &path)) return false;
  for (int attempt = 0; attempt < 2; ++attempt) {  // a stale keep-alive socket gets one retry
    if (!img_http.begin(host)) return false;
    JpegSink sink(dst, size);
    int status = img_http.request("GET", path, nullptr, nullptr, nullptr, &sink);
    if (status) return status == 200 && sink.ok;
  }
  return false;
}
}  // namespace

void images_cover_placeholder() {
  if (cover_px) px_fill(cover_px, kCoverSize * kCoverSize, 0x2945);  // #282828
}

bool images_init() {
  decoder_init();
  if (!cover_px) cover_px = alloc_px(kCoverSize * kCoverSize * 2);
  if (!cover_px) return false;
  init_dsc(cover_dsc, cover_px, kCoverSize);
  images_cover_placeholder();
  for (uint8_t i = 0; i < kThumbSlots; ++i) {
    if (!thumb_px[i]) thumb_px[i] = alloc_px(kThumbSize * kThumbSize * 2);
    if (!thumb_px[i]) return false;
    px_fill(thumb_px[i], kThumbSize * kThumbSize, 0x2020);
    init_dsc(thumb_dsc[i], thumb_px[i], kThumbSize);
  }
  Serial.printf("[img] pixel buffers in %s, byte heap free=%u\n",
                reinterpret_cast<uintptr_t>(cover_px) >= 0x40000000u ? "IRAM" : "DRAM",
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT));
  return true;
}

bool images_load_cover(const char* url) { return cover_px && load(url, cover_px, kCoverSize); }

const lv_image_dsc_t* images_cover() { return &cover_dsc; }

bool images_load_thumb(const char* url, uint8_t slot) {
  if (slot >= kThumbSlots) return false;
  return load(url, thumb_px[slot], kThumbSize);
}

void images_mark_updated(int which) {
  if (which == 0) lv_image_cache_drop(&cover_dsc);
  else if (which > 0 && which <= kThumbSlots) lv_image_cache_drop(&thumb_dsc[which - 1]);
}

const lv_image_dsc_t* images_thumb(uint8_t slot) { return slot < kThumbSlots ? &thumb_dsc[slot] : nullptr; }
