// Interpolates the playback position between polls (spec 6.4 ①).
#pragma once

#include <cstdint>

namespace sp {

class PlaybackClock {
 public:
  void sync(uint32_t progressMs, uint32_t durationMs, bool playing, uint32_t nowMs);
  void setPlaying(bool playing, uint32_t nowMs);
  void seekLocal(uint32_t ms, uint32_t nowMs);
  // Never exceeds the track duration.
  uint32_t positionAt(uint32_t nowMs) const;

 private:
  uint32_t baseMs_ = 0, durationMs_ = 0, syncedAt_ = 0;
  bool playing_ = false;
};

}  // namespace sp
