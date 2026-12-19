// Four-corner touch calibration stored in NVS (spec 6.4 ⑧, risk table).
#pragma once

// Blocking: draws a cross in each corner, waits for taps, stores the result.
bool touch_calib_run();
// Load stored calibration into the touch driver. False when none is stored.
bool touch_calib_load();
