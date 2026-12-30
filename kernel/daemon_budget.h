// SPDX-License-Identifier: GPL-3.0-or-later

// Holds back a file daemon that never rests. XNU gives background work a share of the CPU and
// ends what exceeds it; here a daemon that goes round in a loop would keep a core or more busy
// for as long as iOS runs (on an XRING O3, fileproviderd took 1.0 to 1.3 CPUs with the phone at
// rest). It may use kBurstNs at once, so real work after a start or a change is not slowed, and
// kPercent of one CPU after that: beyond it, a thread's next system calls start late.
#pragma once

#include <time.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>

namespace idroid::daemon_budget {

constexpr int64_t kBurstNs = 5'000'000'000;
constexpr int64_t kPercent = 35;
constexpr int64_t kLongestWaitNs = 20'000'000;

struct Budget {
  std::atomic<int64_t> cpu{0}, wall{0};  // the account's last empty point

  // How long the caller has to wait, 0 for not at all.
  int64_t wait_ns(int64_t cpu_now, int64_t wall_now) {
    const int64_t from = wall.load(std::memory_order_relaxed);
    const int64_t used = cpu_now - cpu.load(std::memory_order_relaxed);
    const int64_t over = used - (wall_now - from) * kPercent / 100;
    if (!from || over <= 0) {  // a race of two threads here only moves the point a little
      cpu.store(cpu_now, std::memory_order_relaxed);
      wall.store(wall_now, std::memory_order_relaxed);
      return 0;
    }
    if (over <= kBurstNs) return 0;
    return std::min((over - kBurstNs) * 100 / kPercent, kLongestWaitNs);
  }
};

inline bool applies(const char* path) {
  if (!path) return false;
  const char* name = strrchr(path, '/');
  name = name ? name + 1 : path;
  return !strcmp(name, "fileproviderd") || !strcmp(name, "spaceattributiond");
}

}  // namespace idroid::daemon_budget
