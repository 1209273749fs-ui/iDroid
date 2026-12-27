// SPDX-License-Identifier: GPL-3.0-or-later
// An iPhone Duo's hinge from a host's: where flat is, and how fast it turns.
//
// iOS begins to fold as the hinge leaves 175 degrees (the default settings of
// SpringBoardFoundation's device pose): it lights the outer display and draws the fold over
// everything. A host's flat hinge need not read 180: a Xiaomi 18 Fold's reads 177 to 179 in whole
// degrees, and less as the hands that hold it flex it. iOS lights the other display ahead too, for a
// hinge that turns faster than 40 degrees a second, which one step of such a sensor looks like
// where it is divided by the time since the sample before.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

class Hinge {
 public:
  struct Reading {
    double degrees, velocity;  // degrees a second
  };

  // From kBend on the angle runs ahead of the host's, to be flat from kFlat on.
  static constexpr double kBend = 150, kFlat = 168;
  // A turn is measured over this long.
  static constexpr uint64_t kSpan = 100000000;

  static double angle(double host) {
    if (host <= kBend) return host;
    return std::min(180.0, kBend + (host - kBend) * (180 - kBend) / (kFlat - kBend));
  }

  Reading read(double host, uint64_t time_ns) {
    const double now = angle(host);
    if (n_ && time_ns < kept_[n_ - 1].time) time_ns = kept_[n_ - 1].time;
    // The sensor speaks as the angle changes: what it said last held until then.
    while (n_ > 1 && kept_[1].time + kSpan <= time_ns) drop();
    const double before = n_ ? kept_[0].degrees : now;
    if (n_ == kKept) drop();
    kept_[n_++] = {time_ns, now};
    return {now, (now - before) * 1e9 / kSpan};
  }

 private:
  static constexpr size_t kKept = 32;
  struct Sample {
    uint64_t time;
    double degrees;
  };
  void drop() { std::copy(kept_ + 1, kept_ + n_--, kept_); }
  Sample kept_[kKept];
  size_t n_ = 0;
};
