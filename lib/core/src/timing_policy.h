// Screen power and polling cadence (spec 6.4 shared behaviour, 6.8).
#pragma once

#include <cstdint>

namespace sp {

enum class ScreenPower { On, Dimmed, Off };

inline constexpr uint32_t kDimAfterMs = 3 * 60 * 1000;
inline constexpr uint32_t kOffAfterMs = 10 * 60 * 1000;

ScreenPower screenPowerFor(uint32_t idleMs, bool isPlaying);
uint32_t pollIntervalMs(ScreenPower power, bool isPlaying);
// Wrap-safe millis() deadline check (millis wraps after 49.7 days).
bool timeReached(uint32_t now, uint32_t deadline);

}  // namespace sp
