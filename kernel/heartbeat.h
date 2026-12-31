// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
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
// Three ways out:
//
// kFixed (--fixed-refresh): the phone is told it has none of that panel (kWholeRefreshes,
// QuartzCore's own switch), and beats once a refresh as the others do: 80 asked for is then
// every refresh, and 60 every other. The two go together: either alone halves or doubles the
// rate. But this also turns off what lets the compositor follow the slowest rate that will do:
// it drew a 30 fps video 120 times a second.
//
// kHalf (--half-refreshes): the panel as it is, 80 and all, and 60 for what states no rate.
//
// kFollow: the adaptive panel, so that a picture which changes 30 times a second is drawn 30
// times, but what states no rate runs at 120 and not 60 (kUnstatedAtFull, QuartzCore's own
// switch, what an iPad's adaptive panel gets), and no frame is asked to last three beats
// (kNoThreeBeats): what would, lasts two.
enum class Pace { kFixed, kHalf, kFollow };
inline constexpr const char* kWholeRefreshes = "CA_DISABLE_APT=1";
inline constexpr const char* kUnstatedAtFull = "CA_FRAME_RATE_POLICY=2";
inline int heartbeat_rate(const char* machine, int hz, Pace pace = Pace::kFixed) {
  return pace != Pace::kFixed && adaptive_panel(machine) ? hz * 2 : hz;
}

// Where QuartzCore of V68AP / 24B91034 says "three beats" of its own accord, and "two" there.
// The process's copy of the pages is changed (kernel/loader.cpp), not the prepared cache: which
// pace a boot has is chosen as it starts.
struct BeatWord {
  uint64_t addr;
  uint32_t was, now;
};
inline constexpr BeatWord kNoThreeBeats[] = {
    // The third entry of the table a rate is rounded down in (frame_interval_table, used by
    // CAFrameRateToFrameInterval and the two next to it).
    {0x18466835C, 3, 2},
    // FrameRateArbitrator::arbitrate: what 120 and "60 or slower" together settle for. mov w13, #3
    {0x18460E7D8, 0x5280006D, 0x5280004D},
    // IOMFBDisplay::recompute_server_frame_interval_locked, the compositor's own copy of the same:
    // mov w27, #3 (the shortest) and mov w11, #3 (the longest beside a wish for 120).
    {0x18463473C, 0x5280007B, 0x5280005B},
    {0x184634750, 0x5280006B, 0x5280004B},
};
inline constexpr const char* kNoThreeBeatsBuild = "24B91034";

// The pace of a boot: `asked`, or kFixed where kFollow's addresses are not this system's.
inline Pace pace_for(const char* machine, const char* build, Pace asked) {
  if (!adaptive_panel(machine)) return Pace::kFixed;
  if (asked == Pace::kFollow && (!build || strcmp(build, kNoThreeBeatsBuild) != 0)) return Pace::kFixed;
  return asked;
}
inline Pace g_pace = Pace::kFixed;  // this boot's; set before launchd starts

}  // namespace idroid
