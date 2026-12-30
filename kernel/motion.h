// SPDX-License-Identifier: GPL-3.0-or-later

// While something moves on the screen: from a touch until the animation its lift starts has
// settled. An app's constrained libdispatch work then takes fewer CPUs at once. On an XRING O3
// Photos' decoders held a CPU in a quarter of what the compositor and the Home Screen waited for
// one as apps opened and closed, and all their work came in those seconds. Only the window's end
// crosses process boundaries.
#pragma once

#include <time.h>

#include <atomic>
#include <cstdint>

namespace idroid::motion {

inline std::atomic<uint32_t>* until;  // in the shared arena; null: no window ever
inline std::atomic<uint32_t>* first_until;  // the same, of an app's opening or closing (on_switch)
constexpr uint32_t kSettleMs = 1200;  // an app opens or closes, and a first slide may begin
constexpr uint32_t kRefreshMs = 300;  // moves renew the window this often, not each one
constexpr int kAppWorkers = 3;        // an app's constrained workers at once meanwhile
constexpr uint32_t kSwitchMs = 350;   // most of the way an app's picture moves as it opens or closes
constexpr int kSwitchWorkers = 1;     // and the workers meanwhile

inline uint32_t now_ms() {
  timespec t{};
  clock_gettime(CLOCK_MONOTONIC, &t);
  return static_cast<uint32_t>(t.tv_sec * 1000ull + t.tv_nsec / 1000000);
}
constexpr uint32_t remaining(uint32_t end, uint32_t now) {
  const uint32_t left = end - now;  // milliseconds wrap
  return end && left <= kSettleMs ? left : 0;
}
constexpr uint32_t end_after(uint32_t now) { return now + kSettleMs ? now + kSettleMs : 1; }

// A touch's phase (0 down, 1 moves, 2 lifted, 3 cancelled) or the Home button. Each may start or
// carry on an animation, a cancelled one too: the Home gesture takes the touch from the app.
inline void on_touch() {
  if (!until) return;
  const uint32_t now = now_ms();
  if (remaining(until->load(std::memory_order_relaxed), now) + kRefreshMs < kSettleMs)
    until->store(end_after(now), std::memory_order_relaxed);
}
inline void on_lift() {
  if (until) until->store(end_after(now_ms()), std::memory_order_relaxed);
}
// A lift that opens or closes an app, as far as the touch tells: a tap, or a finger that came in
// over an edge. Not a flick: a list that slides on needs its pictures decoded at once.
inline void on_switch() {
  if (!first_until) return;
  const uint32_t end = now_ms() + kSwitchMs;
  first_until->store(end ? end : 1, std::memory_order_relaxed);
}
constexpr uint32_t kTapMs = 300;
constexpr float kTapTravel = 0.02f;  // of the screen's width or height
constexpr bool switches(bool from_edge, uint32_t held_ms, float dx, float dy) {
  return from_edge || (held_ms < kTapMs && dx < kTapTravel && dx > -kTapTravel && dy < kTapTravel && dy > -kTapTravel);
}
inline uint32_t switching_ms() {
  return first_until ? remaining(first_until->load(std::memory_order_relaxed), now_ms()) : 0;
}
// Milliseconds to wait before asking again whether more workers may run, 0 where all may. No longer
// than an app's opening: another process starts that window, which may end before the one that a
// thread already waits for.
inline uint32_t next_look_ms() {
  if (const uint32_t first = switching_ms()) return first;
  const uint32_t left = until ? remaining(until->load(std::memory_order_relaxed), now_ms()) : 0;
  return left > kSwitchMs ? kSwitchMs : left;
}
inline bool now_moving() {
  return until && remaining(until->load(std::memory_order_relaxed), now_ms());
}

// The runnable constrained workers a process may have: `cap` as ever, fewer (`moving_cap`, 0 for a
// process that is not held) while something moves, but not for a request of what draws. At least
// one: nothing may wait for the window's end to run at all.
constexpr int workers(int cap, int moving_cap, bool moving, bool draws) {
  return !moving_cap || !moving || draws || cap <= moving_cap ? cap : moving_cap < 1 ? 1 : moving_cap;
}

}  // namespace idroid::motion
