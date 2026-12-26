// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstring>

namespace idroid {

// Core Animation's beats a second (CA_HEARTBEAT_RATE, read by QuartzCore's
// AppleInternalDisplay::heartbeat_rate) for a panel that refreshes `hz` times a second.
//
// On most phones a frame may last one beat, so the beat is the refresh. A phone with an
// adaptive-refresh panel (MobileGestalt SupportsPerseus) counts in half refreshes: its
// shortest frame is two beats (hardware_minimum_frame_duration) and its ordinary one four
// (preferred_frame_duration), 120 and 60 frames a second at the 240 beats QuartzCore derives
// for it when the variable is not set. Given the refresh itself, it drew at half of it: at
// most 60 frames a second on a 120 Hz screen, and 30 with 60 Hz.
inline int heartbeat_rate(const char* machine, int hz) {
  const bool half_refresh_beats = machine && !strcmp(machine, "iPhone19,4");  // iPhone Duo
  return half_refresh_beats ? hz * 2 : hz;
}

}  // namespace idroid
