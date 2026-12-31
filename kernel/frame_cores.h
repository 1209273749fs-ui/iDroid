// SPDX-License-Identifier: GPL-3.0-or-later

// The threads that make the frames, on the CPUs that are fast enough, while a finger moves
// something and until what its lift started has settled.
//
// **Measured** on an XRING O3 while the App Store's product page was scrolled for 20 s: all 60
// stops of 14 to 80 ms were the App Store's main thread at work without a pause (laying out
// cells, and UIKit's prefetching of the next ones). It did 70% of its work on the middle four
// CPUs, which the phone holds at 2.54 GHz and which were 61% busy, so that others also took its
// CPU 2000 times; the two prime ones may reach 3.1 to 3.9 GHz and stood idle for two thirds of
// the time. The compositor did 27% of its own on the efficiency CPUs.
//
// home_cores.h does the same for SpringBoard with a thread that watches. An app that is not in
// front is suspended and must not be woken by each touch, so here the thread moves itself, at its
// first trap after the touch (launch_boost.h has the parts). Only the window's end is shared.
#pragma once

#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>

#include "cpu_topo.h"
#include "launch_boost.h"
#include "motion.h"

namespace idroid::frame_cores {

inline std::atomic<uint32_t>* until;  // in the shared arena; null: off (--no-frame-cores)
constexpr uint32_t kWindowMs = 2500;   // a list that was flicked slides on this long
constexpr uint32_t kRefreshMs = 500;   // moves renew the window this often, not each one
constexpr int64_t kLookAgainNs = 5'000'000'000;  // heat may have slowed the fast CPUs since

enum class Who : uint8_t { kNone = 0, kApp, kCompositor };
inline thread_local Who t_who = Who::kNone;
inline thread_local uint32_t t_seen = 0;
inline thread_local int64_t t_placed_ns = 0;

constexpr uint32_t remaining(uint32_t end, uint32_t now) {
  const uint32_t left = end - now;  // milliseconds wrap
  return end && left <= kWindowMs ? left : 0;
}

// Every phase: a cancelled touch too, as the Home gesture takes it from the app and animates.
inline void on_touch(uint32_t phase, uint32_t now) {
  if (!until) return;
  if (phase == 1 && remaining(until->load(std::memory_order_relaxed), now) + kRefreshMs >= kWindowMs) return;
  until->store(now + kWindowMs ? now + kWindowMs : 1, std::memory_order_relaxed);
}

// An app gets the prime CPUs, with SpringBoard's main thread. The compositor gets every CPU but the
// efficiency ones: as an app opens there are three such threads, and only two prime CPUs.
inline bool choose(Who who, const cpu_topo::Info& info, const cpu_set_t& allowed, cpu_set_t* fast) {
  if (who == Who::kApp) return home_cores::choose(info, allowed, fast);
  if (!info.heterogeneous) return false;
  CPU_AND(fast, &allowed, &info.p_mask);
  return CPU_COUNT(fast) >= 2 && !CPU_EQUAL(fast, &allowed);
}

struct CpuText { char text[96]; };
inline CpuText cpu_text(const cpu_set_t& set) {  // as "4-7,9"
  CpuText t{};
  size_t n = 0;
  for (int c = 0; c < CPU_SETSIZE && n + 16 < sizeof t.text; ++c) {
    if (!CPU_ISSET(c, &set)) continue;
    const int first = c;
    while (c + 1 < CPU_SETSIZE && CPU_ISSET(c + 1, &set)) ++c;
    n += static_cast<size_t>(snprintf(t.text + n, sizeof t.text - n, first == c ? "%s%d" : "%s%d-%d", n ? "," : "", first, c));
  }
  return t;
}

// At a trap of such a thread. A load and a comparison unless there was a touch since.
inline void look(const cpu_topo::Info& info = cpu_topo::info()) {
  if (!until) return;
  const uint32_t end = until->load(std::memory_order_relaxed);
  if (end == t_seen) return;
  t_seen = end;
  const uint32_t left = remaining(end, motion::now_ms());
  if (!left) return;
  const int64_t now = launch_boost::seams().now_ns();
  if (now - t_placed_ns < kLookAgainNs && launch_boost::extend(left * 1'000'000LL)) return;
  cpu_set_t allowed{}, fast{};
  // An app that has just started keeps what is left of its launch window.
  const int64_t limit = std::max<int64_t>(left * 1'000'000LL, launch_boost::left_ns());
  launch_boost::end();  // to see all the CPUs the thread may have
  if (!launch_boost::allowed_cpus(&allowed) || !choose(t_who, info, allowed, &fast) ||
      !launch_boost::begin_on(fast, allowed, limit))
    return;
  if (!t_placed_ns)
    logf("frame-cores: pid %d tid %d %s: CPUs %s of %s", getpid(), gettid(),
         t_who == Who::kApp ? "app" : "compositor", cpu_text(launch_boost::tls_state.fast).text, cpu_text(allowed).text);
  t_placed_ns = now;
}

inline void leave() {  // another program, or a fork's child
  t_who = Who::kNone;
  t_seen = 0;
  t_placed_ns = 0;
}

}  // namespace idroid::frame_cores
