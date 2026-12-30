// SPDX-License-Identifier: GPL-3.0-or-later
// The hinge iOS is told of (kernel/hinge.h).
#include "../../kernel/hinge.h"

#include <cmath>
#include <cstdio>

static int failed = 0;
static void check(bool ok, const char* what) {
  printf("%s %s\n", ok ? "ok" : "FAIL", what);
  failed += !ok;
}

int main() {
  constexpr uint64_t kMs = 1000000;
  bool rises = true;
  for (double d = 1; d <= 180; ++d) rises &= Hinge::angle(d) >= Hinge::angle(d - 1);
  check(rises && Hinge::angle(0) == 0 && Hinge::angle(90) == 90 && Hinge::angle(180) == 180, "the angle runs from shut to flat");
  check(Hinge::angle(Hinge::kBend) == Hinge::kBend && Hinge::angle(Hinge::kBend + 0.001) < Hinge::kBend + 0.01, "with no step");

  Hinge flat;
  bool still = true;
  const double shaken[] = {177, 179, 177, 172, 170, 178, 168, 179};
  uint64_t t = 1000 * kMs;
  for (double d : shaken) {
    const auto r = flat.read(d, t += 3 * kMs);
    still &= r.degrees == 180 && r.velocity == 0;
  }
  check(still, "a flat hinge that flexes stays flat and still");

  Hinge half;
  half.read(90, 1000 * kMs);
  check(std::fabs(half.read(92, 1001 * kMs).velocity) < 40, "a step of the sensor is no turn");

  Hinge fold;
  fold.read(120, 1000 * kMs);
  double least = 0, last = 0;
  for (int i = 1; i <= 20; ++i) {
    // At rest for ten seconds, then 300 degrees a second.
    last = fold.read(120 - 5 * i, (11000 + i * 1000 / 60) * kMs).velocity;
    least = std::min(least, last);
  }
  check(last < -270 && last > -340 && least > -340, "a fold is as fast as it is");

  Hinge back;
  back.read(100, 1000 * kMs);
  check(std::isfinite(back.read(80, 900 * kMs).velocity), "a sample out of order divides by nothing");
  printf(failed ? "%d failed\n" : "all passed\n", failed);
  return failed != 0;
}
