// Cover art and list thumbnails: JPEG over HTTPS -> TJpgDec (scaled) -> fixed RGB565 buffers.
// Loads run on the network task; images_mark_updated() runs on the UI task.
#pragma once

#include <cstdint>

#include <lvgl.h>

inline constexpr int kCoverSize = 132;
inline constexpr int kThumbSize = 30;
inline constexpr uint8_t kThumbSlots = 7;  // 6 pooled list rows + the Detail header

// Allocates the pixel buffers (in IRAM when it has room, see images.cpp) and registers the
// LVGL decoder that reads them. Call after lv_init().
bool images_init();
// Fills the cover with a neutral placeholder (no cover / decode failed).
void images_cover_placeholder();
// url: https://i.scdn.co/image/... (fetched over plain HTTP: public images, no TLS memory/time).
// Decoded at the largest 1/2^n scale that still covers the target size, then centre-cropped.
// False on network/decode errors (progressive JPEGs too).
bool images_load_cover(const char* url);
const lv_image_dsc_t* images_cover();
bool images_load_thumb(const char* url, uint8_t slot);
const lv_image_dsc_t* images_thumb(uint8_t slot);
// UI task only (LVGL is not thread-safe): drop LVGL's cache after a load finished.
// which: 0 = cover, slot + 1 = thumbnail.
void images_mark_updated(int which);
