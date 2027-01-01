// SPDX-License-Identifier: GPL-3.0-or-later

// Host test of kernel/display_backlog.h: when the display's pictures are late because of the GPU.
//   scripts/test-host.sh
#include <stdio.h>

#include "../../kernel/display_backlog.h"

static constexpr uint64_t kMs = 1000000, kPeriod = 1000000000 / 120;
static int failures;
static void check(bool ok, const char* what) {
  printf("%s %s\n", ok ? "ok" : "FAIL", what);
  if (!ok) ++failures;
}

int main() {
  idroid::DisplayBacklog b;
  uint64_t t = 1000 * kMs;
  const auto give = [&](uint64_t late_ms, uint64_t kept_ms = 0, uint64_t period = kPeriod) {
    t += 8 * kMs;
    return b.shown(t, t + late_ms * kMs, kept_ms ? t + kept_ms * kMs : 0, period);
  };
  check(!give(3) && !give(12), "pictures on time");
  check(!give(40) && !give(3), "one late picture is no backlog");
  check(!give(20) && give(28) && give(50), "two in a row are");
  check(!give(9) && !give(20) && give(20), "over with the first on time, and it may come again");
  check(!give(27, 25) && !give(27, 25), "one kept for its pace is not late");
  check(!give(60, 25) && give(60, 25), "but what comes late even so is");
  check(!give(60, 0, 0) && !give(60, 0, 0), "nothing is said where no refresh is known");
  printf(failures ? "%d failed\n" : "all passed\n", failures);
  return failures ? 1 : 0;
}
