// SPDX-License-Identifier: GPL-3.0-or-later

// --home-cores: an opt-in experiment for the work SpringBoard does before the
// compositor has a frame to report. Only the deadline crosses process boundaries.
#pragma once

#include <sched.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <mutex>

#include "cpu_topo.h"
#include "shm.h"

namespace idroid::home_cores {

inline std::atomic<uint32_t>* until;  // in the shared arena, null unless requested
constexpr uint32_t kLimitMs = 80;

// --home-prime: the window lasts as long as a finger moves and a little past its lift, over every
// swap, and takes the fastest cluster alone. On an XRING O3 (iPhone Duo) the middle four of its six
// P CPUs stay at 2.42 of their 3.69 GHz, while the two prime ones reach 3.1 to 3.9 (**measured**,
// a perf recording of v54): sliding to the App Library SpringBoard's main thread did 10% of its
// work on the prime CPUs, which stood idle nine tenths of the time.
inline bool sliding = false;               // set before the first fork
constexpr uint32_t kSlideMs = 800;         // the page settles in this time after a lift
constexpr uint32_t kSlideRefreshMs = 300;  // moves renew the window this often, not each one
inline uint32_t limit_ms() { return sliding ? kSlideMs : kLimitMs; }
// Whether `fast` may run faster than `other` just now (launch_boost::sys_p_faster_now); heat can
// cap the prime cluster below the others.
inline bool (*faster_now)(const cpu_set_t& fast, const cpu_set_t& other) = nullptr;

inline uint32_t now_ms() {
  using namespace std::chrono;
  return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

inline uint32_t remaining(uint32_t end, uint32_t now) {
  const uint32_t left = end - now;  // monotonic milliseconds wrap
  return end && left <= limit_ms() ? left : 0;
}

inline void begin() {
  if (!until) return;
  uint32_t end = now_ms() + limit_ms();
  until->store(end ? end : 1);
  shm::futex_wake_all(until);
}

inline void end() {
  if (until && until->load() && until->exchange(0)) shm::futex_wake_all(until);
}

// The compositor's next frame begins: the one the touch waited for, unless a slide wants them all.
inline void on_swap() {
  if (!sliding) end();
}

inline constexpr bool touch_starts(uint32_t phase) { return phase == 0 || phase == 2; }
inline constexpr bool touch_cancels(uint32_t phase) { return phase == 3; }

// Finger down (0) starts the bounded P-core window for SpringBoard's touch handling, and
// finger lift (2) refreshes it so tap recognition, App launch, and fling start stay on P-cores
// until the first SwapBegin clears it. Cancel (3) ends the window immediately.
inline void on_touch_phase(uint32_t phase) {
  if (touch_starts(phase)) begin();
  else if (touch_cancels(phase)) end();
  else if (sliding && until && remaining(until->load(), now_ms()) + kSlideRefreshMs < kSlideMs) begin();
}

inline bool choose(const cpu_topo::Info& info, const cpu_set_t& allowed, cpu_set_t* fast) {
  if (!info.heterogeneous) return false;
  if (sliding) {
    cpu_set_t other;
    CPU_AND(fast, &allowed, &info.prime_mask);
    CPU_XOR(&other, &allowed, fast);
    if (CPU_COUNT(fast) >= 2 && CPU_COUNT(&other) && (!faster_now || faster_now(*fast, other))) return true;
  }
  CPU_AND(fast, &allowed, &info.p_mask);
  return CPU_COUNT(fast) >= 2 && !CPU_EQUAL(fast, &allowed);
}

// The clocks each cluster runs at and may reach, at most once in 10 s of sliding.
inline void say_clocks(const cpu_set_t& fast) {
  static uint32_t said = 0;
  const uint32_t now = now_ms();
  if (said && now - said < 10000) return;
  said = now ? now : 1;
  auto khz = [](int cpu, const char* what) {
    char path[96];
    snprintf(path, sizeof path, "/sys/devices/system/cpu/cpu%d/cpufreq/%s", cpu, what);
    long v = 0;
    if (FILE* f = fopen(path, "re")) {
      if (fscanf(f, "%ld", &v) != 1) v = 0;
      fclose(f);
    }
    return v / 1000;
  };
  char line[240];
  size_t n = 0;
  long before = -1;
  for (int c = 0; c < cpu_topo::info().total && n < sizeof line - 48; ++c) {
    const long most = khz(c, "cpuinfo_max_freq");
    if (most == before) continue;
    before = most;
    n += static_cast<size_t>(snprintf(line + n, sizeof line - n, "%s cpu%d %ld, may %ld of %ld", n ? ";" : "", c,
                                      khz(c, "scaling_cur_freq"), khz(c, "scaling_max_freq"), most));
  }
  logf("home-cores: Home slides on %d CPUs from cpu%d; MHz:%s", CPU_COUNT(&fast),
       [&] { for (int c = 0; c < CPU_SETSIZE; ++c) if (CPU_ISSET(c, &fast)) return c; return -1; }(), n ? line : " unread");
}

struct Placement {
  std::mutex lock;
  const pid_t main = getpid();
  cpu_set_t saved{}, fast{};
  bool enabled = true, placed = false;

  void restore() {
    if (!placed) return;
    cpu_set_t current{};
    // Leave an intervening change of cpuset or affinity alone.
    if ((sched_getaffinity(main, sizeof current, &current) || CPU_EQUAL(&current, &fast)) &&
        sched_setaffinity(main, sizeof saved, &saved) != 0) {
      // Do not overwrite the original mask on the next touch.
      logf("home-cores: cannot restore affinity (errno %d)", errno);
      return;
    }
    placed = false;
  }
};

// Process lifetime, like the watcher. An exec in the same Linux process can
// leave host threads running, so disable the old placement on an image change.
inline std::atomic<Placement*> owner;
inline bool needs_watcher(bool selected) {
  auto* p = owner.load();
  if (!p || p->main != getpid()) return selected && gettid() == getpid();
  std::lock_guard guard(p->lock);
  p->enabled = selected;
  if (!selected) p->restore();
  return false;
}

// A child inherits its creator's affinity. End the placement before cloning
// a thread or process and keep the watcher out until creation has finished.
inline std::unique_lock<std::mutex> before_clone() {
  auto* p = owner.load();
  if (!p || p->main != gettid()) return {};
  std::unique_lock guard(p->lock);
  p->restore();
  return guard;
}

// Sleep in SpringBoard itself. No foreign TID to look up or reuse, no polling,
// and a bounded wait even on a long press that never produces a swap.
inline void* watch(void* arg) {
  auto& p = *static_cast<Placement*>(arg);
  for (;;) {
    uint32_t end = until->load();
    if (!end) {
      shm::wait_raw(until, 0, -1);
      continue;
    }
    {
      std::lock_guard guard(p.lock);
      if (p.enabled && !p.placed && remaining(end, now_ms()) && until->load() == end &&
          !sched_getaffinity(p.main, sizeof p.saved, &p.saved) &&
          choose(cpu_topo::info(), p.saved, &p.fast))
        p.placed = sched_setaffinity(p.main, sizeof p.fast, &p.fast) == 0;
      else if (sliding && p.placed) {  // a long slide: heat may have capped the fast CPUs since
        cpu_set_t again{};
        if (!choose(cpu_topo::info(), p.saved, &again) || !CPU_EQUAL(&again, &p.fast)) p.restore();
      }
      if (sliding && p.placed) say_clocks(p.fast);
    }
    while (until->load() == end) {
      uint32_t left = remaining(end, now_ms());
      if (!left) break;
      shm::wait_raw(until, end, left * 1000000LL);
    }
    // A move renewed the slide's window: stay placed.
    if (sliding && remaining(until->load(), now_ms())) continue;
    std::lock_guard guard(p.lock);
    p.restore();
    until->compare_exchange_strong(end, 0);
  }
}

}  // namespace idroid::home_cores
