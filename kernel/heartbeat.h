// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstring>

namespace idroid {

// Whether QuartzCore takes the phone for one with an adaptive-refresh panel (MobileGestalt
// SupportsPerseus, by the model), whose pictures can stay for any number of half refreshes.
inline bool adaptive_panel(const char* machine) {
  return machine && !strcmp(machine, "iPhone19,4");  // iPhone Duo
}

// Core Animation's beats a second (CA_HEARTBEAT_RATE, read by QuartzCore's
// AppleInternalDisplay::heartbeat_rate) for a panel that refreshes `hz` times a second.
//
// On most phones a frame may last one beat, so the beat is the refresh. A phone with an
// adaptive panel counts in half refreshes: its shortest frame is two beats
// (hardware_minimum_frame_duration) and its ordinary one four (preferred_frame_duration), 120
// and 60 frames a second at 240 beats. Given the refresh itself, it drew at half of it.
//
// The host's panel has one rate, though, and a frame of three beats (80 a second, which iOS
// picks for a scroll that slows down) is 1.5 of its refreshes: shown for one and two in turn.
// So such a phone is told it has none of that panel (kWholeRefreshes, QuartzCore's own
// switch), and beats once a refresh as the others do: 80 asked for is then every refresh, and
// 60 every other. The two go together: either alone halves or doubles the rate. `adaptive`
// keeps the half refreshes (--half-refreshes).
inline constexpr const char* kWholeRefreshes = "CA_DISABLE_APT=1";
inline int heartbeat_rate(const char* machine, int hz, bool adaptive = false) {
  return adaptive && adaptive_panel(machine) ? hz * 2 : hz;
}

}  // namespace idroid
