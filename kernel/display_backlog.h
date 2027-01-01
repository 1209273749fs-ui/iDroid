// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stdint.h>

namespace idroid {

// Whether the display's pictures come later and later because the GPU takes longer for one than a
// refresh. **Measured** on an iPhone Duo on an XRING O3 (v2.2.3), as Control Center is pulled down:
// the compositor gives a picture each 8 ms, the GPU takes 8 to 12 ms for one, and from 3 ms the time
// from SwapEnd to the glass goes up to 50 to 70 ms. So what the finger does is seen that much later.
//
// One late picture is no backlog: a large image or a new pipeline makes one. Two in a row are. It is
// over with the first that is on time again.
class DisplayBacklog {
 public:
  // A picture given at `given_ns` is on the glass at `shown_ns`; it was not to be there before
  // `not_before_ns` (0: at once). `period_ns`: a refresh, 0 where it is not known.
  bool shown(uint64_t given_ns, uint64_t shown_ns, uint64_t not_before_ns, uint64_t period_ns) {
    const uint64_t from = not_before_ns > given_ns ? not_before_ns : given_ns;  // what was kept back on purpose is not late
    const bool late = period_ns && shown_ns > from && shown_ns - from > 2 * period_ns;
    late_ = late ? (late_ < 2 ? late_ + 1 : 2) : 0;
    return behind();
  }
  bool behind() const { return late_ >= 2; }

 private:
  int late_ = 0;
};

}  // namespace idroid
