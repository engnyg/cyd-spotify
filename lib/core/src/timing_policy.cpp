#include "timing_policy.h"

namespace sp {

ScreenPower screenPowerFor(uint32_t idleMs, bool isPlaying) {
  if (isPlaying) return ScreenPower::On;
  if (idleMs >= kOffAfterMs) return ScreenPower::Off;
  if (idleMs >= kDimAfterMs) return ScreenPower::Dimmed;
  return ScreenPower::On;
}

bool timeReached(uint32_t now, uint32_t deadline) { return int32_t(now - deadline) >= 0; }

uint32_t pollIntervalMs(ScreenPower power, bool isPlaying) {
  switch (power) {
    case ScreenPower::Off:
      return 60000;
    case ScreenPower::Dimmed:
      return 15000;
    case ScreenPower::On:
    default:
      return isPlaying ? 3000 : 5000;
  }
}

}  // namespace sp
