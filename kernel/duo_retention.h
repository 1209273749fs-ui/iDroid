// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>

namespace idroid::proc {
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
