// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <sys/stat.h>
#ifndef _WIN32
#include <unistd.h>
#endif

namespace idroid::proc {
// Some Android app domains cannot read system PSI. Retain the existing
// memory gates in that case. Read only when an extension is otherwise due.
inline bool duo_full_stall(const char* line) {
  unsigned whole = 0, fraction = 0;
  return std::sscanf(line, "full avg10=%u.%u", &whole, &fraction) == 2 && whole >= 10;
}
#ifndef _WIN32
// Only veto extra grace. A missing, stale, future or foreign marker
// never grants additional protection. The writer drops to the app UID.
inline bool duo_stall_marker(const char* root, time_t now) {
  if (!root || !*root || now <= 0) return false;
  char name[4096];
  int n = std::snprintf(name, sizeof name, "%s/../.xring-pressure", root);
  struct stat st{};
  return n > 0 && size_t(n) < sizeof name && !lstat(name, &st) &&
         S_ISREG(st.st_mode) && st.st_uid == getuid() && st.st_size == 0 &&
         st.st_mtime > 0 && st.st_mtime <= now && now - st.st_mtime < 10;
}
inline bool duo_memory_stalled(const char* root) {
  if (duo_stall_marker(root, std::time(nullptr))) return true;
  auto* file = std::fopen("/proc/pressure/memory", "re");
  if (!file) return false;
  char line[192];
  bool stalled = false;
  while (std::fgets(line, sizeof line, file))
    if (duo_full_stall(line)) { stalled = true; break; }
  std::fclose(file);
  return stalled;
}
#endif
// Only soften discretionary LRU trimming of user apps. Never defer a
// pressure kill, use cache-adjusted headroom, or extend helper lifetimes.
constexpr int64_t duo_lru_age(int64_t age, bool foreground_duo, bool helper, bool severe,
                              long available, long free_kb, long swap, long remaining) {
  constexpr int64_t grace = 90LL * 1000000000;
  if (!foreground_duo || helper || severe || age <= 0 || age >= grace ||
      available < 1536L * 1024 || free_kb < 256L * 1024 ||
      swap <= 0 || remaining <= 0 || remaining > swap || remaining < swap / 2)
    return age;
  return grace;
}
}  // namespace idroid::proc
