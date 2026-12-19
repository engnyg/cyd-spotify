// Cover art and list thumbnails: JPEG over HTTPS -> TJpgDec (scaled) -> fixed RGB565 buffers.
// Loads run on the network task; images_mark_updated() runs on the UI task.
#pragma once

#include <cstdint>

#include <lvgl.h>

class Https;

inline constexpr int kCoverSize = 132;
inline constexpr int kThumbSize = 30;
inline constexpr uint8_t kThumbSlots = 10;

bool images_init();
// url: https://i.scdn.co/image/... Decoded at the largest 1/2^n scale that still covers the
// target size, then centre-cropped. False on network/decode errors (progressive JPEGs too).
bool images_load_cover(Https& https, const char* url);
const lv_image_dsc_t* images_cover();
bool images_load_thumb(Https& https, const char* url, uint8_t slot);
const lv_image_dsc_t* images_thumb(uint8_t slot);
// UI task only (LVGL is not thread-safe): drop LVGL's cache after a load finished.
// which: 0 = cover, slot + 1 = thumbnail.
void images_mark_updated(int which);
