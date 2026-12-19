#include "images.h"

#include <Arduino.h>

#include <cstring>

#include <esp_heap_caps.h>

#include "sys/https.h"

extern "C" {
#include "tjpgd.h"
}

namespace {
// Allocated once in images_init() (not static: big .bss starves the heap before the scheduler starts).
uint16_t* cover_px = nullptr;
uint16_t* thumb_px[kThumbSlots] = {};
lv_image_dsc_t cover_dsc;
lv_image_dsc_t thumb_dsc[kThumbSlots];
alignas(4) uint8_t jd_pool[4096];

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
      ctx->dst[dy * ctx->size + dx] = src[(y - rect->top) * rw + (x - rect->left)];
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

bool images_init() {
  if (!cover_px) cover_px = static_cast<uint16_t*>(heap_caps_malloc(kCoverSize * kCoverSize * 2, MALLOC_CAP_8BIT));
  if (!cover_px) return false;
  memset(cover_px, 0x20, kCoverSize * kCoverSize * 2);
  init_dsc(cover_dsc, cover_px, kCoverSize);
  for (uint8_t i = 0; i < kThumbSlots; ++i) {
    if (!thumb_px[i]) thumb_px[i] = static_cast<uint16_t*>(heap_caps_malloc(kThumbSize * kThumbSize * 2, MALLOC_CAP_8BIT));
    if (!thumb_px[i]) return false;
    memset(thumb_px[i], 0x20, kThumbSize * kThumbSize * 2);
    init_dsc(thumb_dsc[i], thumb_px[i], kThumbSize);
  }
  return true;
}

bool images_load_cover(const char* url) { return load(url, cover_px, kCoverSize); }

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
