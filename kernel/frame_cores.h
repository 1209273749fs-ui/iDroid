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

constexpr int64_t kAskForNs = 4'000'000'000;  // a helper's placement is told again after this long

enum class Who : uint8_t { kNone = 0, kApp, kCompositor };
inline thread_local Who t_who = Who::kNone;
inline thread_local uint32_t t_seen = 0;
inline thread_local int64_t t_placed_ns = 0;
inline thread_local int64_t t_refused_ns = 0;  // the host gave neither us nor a helper the CPUs

// The placement a helper with root made for this thread (motion::tell_cores).
struct Asked {
  bool on = false;
  int64_t until_ns = 0, told_ns = 0;
  cpu_set_t saved{}, fast{};
};
inline thread_local Asked t_asked;
// Whether a thread of this process may stand on the helper's CPUs, which one it makes inherits.
inline std::atomic<bool> placed_by_helper{false};
inline cpu_set_t helper_saved;

inline uint64_t bits(const cpu_set_t& set) {
  uint64_t m = 0;
  for (int c = 0; c < 64; ++c)
    if (CPU_ISSET(c, &set)) m |= uint64_t{1} << c;
  return m;
}
inline bool (*tell_cores)(int32_t, uint64_t) = motion::tell_cores;  // (tests take its place)

inline void end_asked() {
  Asked& a = t_asked;
  if (!a.on) return;
  a.on = false;
  tell_cores(gettid(), bits(a.saved));
}

// At a trap while a helper's placement stands.
inline void tick_asked() {
  if (launch_boost::seams().now_ns() >= t_asked.until_ns) end_asked();
}

// A thread that the placed one made begins with its CPUs: those it had before are the new one's.
inline void new_thread() {
  if (!placed_by_helper.load(std::memory_order_acquire)) return;
  cpu_set_t now{};
  if (sched_getaffinity(0, sizeof now, &now) == 0 && !CPU_EQUAL(&now, &helper_saved) &&
      launch_boost::is_subset(now, helper_saved))
    sched_setaffinity(0, sizeof helper_saved, &helper_saved);
}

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
  const uint32_t left = end == t_seen ? 0 : remaining(end, motion::now_ms());
  t_seen = end;
  if (!left) {
    if (t_asked.on) tick_asked();
    return;
  }
  const int64_t now = launch_boost::seams().now_ns();
  if (now - t_placed_ns < kLookAgainNs && launch_boost::extend(left * 1'000'000LL)) return;
  Asked& a = t_asked;
  if (a.on) {
    a.until_ns = std::max<int64_t>(a.until_ns, now + left * 1'000'000LL);
    if (now - a.told_ns < kAskForNs) return;
    a.told_ns = now;  // HyperOS may have put its own back, or heat slowed the fast CPUs
    cpu_set_t other{};
    CPU_XOR(&other, &a.saved, &a.fast);
    if (launch_boost::seams().p_faster_now && !launch_boost::seams().p_faster_now(a.fast, other)) end_asked();
    else tell_cores(gettid(), bits(a.fast));
    return;
  }
  if (t_refused_ns && now - t_refused_ns < kLookAgainNs) return;
  cpu_set_t allowed{}, fast{};
  // An app that has just started keeps what is left of its launch window.
  const int64_t limit = std::max<int64_t>(left * 1'000'000LL, launch_boost::left_ns());
  launch_boost::end();  // to see all the CPUs the thread may have
  if (!launch_boost::allowed_cpus(&allowed)) return;
  // A helper that ended may have left the thread where it put it.
  const bool left_there = a.told_ns && CPU_EQUAL(&allowed, &a.fast);
  if (left_there) allowed = a.saved;
  if (!choose(t_who, info, allowed, &fast)) return;
  // Those CPUs are not to be taken for a placement of our own, which we could not undo.
  if (left_there || !launch_boost::begin_on(fast, allowed, limit)) {
    cpu_set_t other{}, now_has{};
    CPU_XOR(&other, &allowed, &fast);
    if (launch_boost::seams().p_faster_now && !launch_boost::seams().p_faster_now(fast, other)) {
      t_refused_ns = now;
      return;  // heat
    }
    const bool told = tell_cores(gettid(), bits(fast));
    static thread_local bool said = false;
    if (!said) {
      said = true;
      launch_boost::seams().getaffinity(0, sizeof now_has, &now_has);
      logf("frame-cores: pid %d tid %d %s: CPUs %s refused, it has %s; %s", getpid(), gettid(),
           t_who == Who::kApp ? "app" : "compositor", cpu_text(fast).text, cpu_text(now_has).text,
           told ? "asked the helper" : "no helper");
    }
    if (!told) {
      t_refused_ns = now;
      return;
    }
    helper_saved = allowed;
    placed_by_helper.store(true, std::memory_order_release);
    a.on = true;
    a.until_ns = now + limit;
    a.told_ns = now;
    a.saved = allowed;
    a.fast = fast;
    return;
  }
  if (!t_placed_ns)
    logf("frame-cores: pid %d tid %d %s: CPUs %s of %s", getpid(), gettid(),
         t_who == Who::kApp ? "app" : "compositor", cpu_text(launch_boost::tls_state.fast).text, cpu_text(allowed).text);
  t_placed_ns = now;
}

inline void leave() {  // another program, or a fork's child
  t_who = Who::kNone;
  t_seen = 0;
  t_placed_ns = t_refused_ns = 0;
  t_asked = {};
  placed_by_helper.store(false, std::memory_order_relaxed);
}

}  // namespace idroid::frame_cores
