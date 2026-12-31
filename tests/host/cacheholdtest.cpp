// SPDX-License-Identifier: GPL-3.0-or-later

// Host test of which blocks of the shared cache are held, and when (kernel/cache_hold.h).
#include "../../kernel/cache_hold.h"

#include <cstdio>

using namespace idroid::cache_hold;

int main() {
  int failures = 0;
  const auto check = [&](bool ok, const char* what) {
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    failures += !ok;
  };
  const std::vector<Block> all = {{1, 7, 900}, {0, 3, 2000}, {0, 1, kMinShare - 1}, {1, 2, 900}, {0, 9, kMinShare}};
  auto got = pick(all, 10);
  check(got.size() == 4, "a block that few processes share is left to the host");
  check(got[0].file == 0 && got[0].index == 3 && got[1].index == 9 && got[2].index == 2 && got[3].index == 7,
        "picked blocks come in the files' order");
  got = pick(all, 2);
  check(got.size() == 2 && got[0].share == 2000 && got[1].file == 1 && got[1].index == 2,
        "over the cap the most shared stay, the first of equals");
  check(pick(all, 0).empty() && pick({}, 5).empty(), "no cap or no block: nothing");
  constexpr uint64_t mib = 1 << 20;
  check(!hold_now(false, 2100 * mib, 0) && hold_now(false, 2300 * mib, 0), "holds only where there is room");
  check(hold_now(true, 1300 * mib, 384 * mib), "what is held counts as it did before it was");
  check(!hold_now(true, 1100 * mib, 384 * mib), "lets go where memory runs short");
  check(!hold_now(false, 1500 * mib, 0), "and does not take it back at once");
  check(held_of_locked_kb(400000, 6144) == 393856 && held_of_locked_kb(6144, 6144) == 0 &&
            held_of_locked_kb(4L << 20, 0) == 1024L * 1024,
        "what the host itself has locked is not counted as held");
  printf("cacheholdtest: %s\n", failures ? "FAIL" : "PASS");
  return failures != 0;
}
