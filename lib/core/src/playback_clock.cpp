#include "playback_clock.h"

#include "models.h"

namespace sp {

void PlaybackClock::sync(uint32_t progressMs, uint32_t durationMs, bool playing, uint32_t nowMs) {
  baseMs_ = progressMs;
  durationMs_ = durationMs;
  playing_ = playing;
  syncedAt_ = nowMs;
}

void PlaybackClock::setPlaying(bool playing, uint32_t nowMs) {
  baseMs_ = positionAt(nowMs);
  syncedAt_ = nowMs;
  playing_ = playing;
}

void PlaybackClock::seekLocal(uint32_t ms, uint32_t nowMs) {
  baseMs_ = ms;
  syncedAt_ = nowMs;
}

uint32_t PlaybackClock::positionAt(uint32_t nowMs) const {
  uint32_t pos = baseMs_ + (playing_ ? nowMs - syncedAt_ : 0);
  return (durationMs_ && pos > durationMs_) ? durationMs_ : pos;
}

RepeatMode nextRepeat(RepeatMode m) {
  switch (m) {
    case RepeatMode::Off:
      return RepeatMode::Context;
    case RepeatMode::Context:
      return RepeatMode::Track;
    default:
      return RepeatMode::Off;
  }
}

const char* repeatParam(RepeatMode m) {
  switch (m) {
    case RepeatMode::Context:
      return "context";
    case RepeatMode::Track:
      return "track";
    default:
      return "off";
  }
}

}  // namespace sp
