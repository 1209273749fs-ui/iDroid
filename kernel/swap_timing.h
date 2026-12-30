// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <fcntl.h>
#include <unistd.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include "fileport.h"

namespace idroid {

// Where the time of a late frame goes, for the log. The kernel counts for each thread how long it
// ran and how long it stood ready with no CPU to run on (/proc/TID/schedstat). What neither counts
// it slept: it waited for the GPU, for another thread, or for the next refresh. Taken at each swap
// for the thread that gives the swaps and for Home's main thread, that tells work which is too
// much for the CPU from a CPU that was not given and from a wait for something else.
class SwapTiming {
 public:
  struct Clock {
    uint64_t ran = 0, ready = 0;  // ns since the thread began
    bool ok = false;
  };
  struct Sum {
    uint32_t n = 0;  // frames both clocks of the thread are known of
    uint64_t ran = 0, ready = 0;
  };
  struct Kind {  // frames in time, or late ones
    uint32_t frames = 0;
    uint64_t gap = 0;
    Sum swapper, home;
  };

  static Clock parse(const char* text) {
    Clock c;
    char* end = nullptr;
    c.ran = strtoull(text, &end, 10);
    if (end == text || *end != ' ') return {};
    const char* second = end + 1;
    c.ready = strtoull(second, &end, 10);
    c.ok = end != second && (*end == ' ' || *end == '\n');
    return c.ok ? c : Clock{};
  }

  // Keeps the file open: opening it twice a frame was 1% of the compositor's time. It stays that
  // thread's, whatever its number names later, and reading it fails once the thread has ended.
  class Reader {
   public:
    Clock read(int32_t tid) {
      if (tid <= 0) return {};
      if (tid == tid_)
        if (const Clock c = again(); c.ok) return c;
      if (fd_ >= 0) ::close(fd_);
      char path[48];
      snprintf(path, sizeof path, "/proc/%d/schedstat", tid);
      fd_ = ::open(path, O_RDONLY | O_CLOEXEC);
      if (fd_ >= 0)  // out of the numbers the guest sees and closes
        if (const int high = fcntl(fd_, F_DUPFD_CLOEXEC, fileport::kPrivate); high >= 0) {
          ::close(fd_);
          fd_ = high;
        }
      tid_ = tid;
      return again();
    }

   private:
    Clock again() const {
      char text[96];
      const ssize_t n = fd_ < 0 ? -1 : ::pread(fd_, text, sizeof text - 1, 0);
      if (n <= 0) return {};
      text[n] = 0;
      return parse(text);
    }
    int32_t tid_ = 0;
    int fd_ = -1;
  };

  // Whether a gap too long to be one frame's was a stall and not a rest: Home's main thread ran
  // for half of it. To be asked before swap(), which takes the clock.
  bool stalled(uint64_t gap, Clock home) const {
    return gap <= 1000000000ull && home_.ok && home.ok && home.ran >= home_.ran &&
           (home.ran - home_.ran) * 2 >= gap;
  }

  // A swap `gap` ns after the one before it. One not `counted` (the first after a rest) only
  // sets where the next starts.
  void swap(uint64_t gap, bool counted, bool late, Clock swapper, Clock home) {
    if (counted) {
      Kind& k = late ? late_ : in_time_;
      ++k.frames;
      k.gap += gap;
      add(&k.swapper, swapper_, swapper);
      add(&k.home, home_, home);
    }
    swapper_ = swapper;
    home_ = home;
  }

  const Kind& late() const { return late_; }
  const Kind& in_time() const { return in_time_; }
  void clear() { late_ = in_time_ = {}; }

  static double mean_ms(uint64_t ns, uint32_t n) { return n ? static_cast<double>(ns) / n / 1e6 : 0; }

 private:
  // A count that went back is another thread's, which took the place of the one before.
  static void add(Sum* s, const Clock& was, const Clock& is) {
    if (!was.ok || !is.ok || is.ran < was.ran || is.ready < was.ready) return;
    ++s->n;
    s->ran += is.ran - was.ran;
    s->ready += is.ready - was.ready;
  }

  Clock swapper_, home_;
  Kind late_, in_time_;
};

// Late frames told apart by what the finger does: on the glass, just lifted (what moves goes
// from following the finger to a spring), or gone for longer (it coasts and settles).
class TouchPhases {
 public:
  static constexpr uint64_t kLiftNs = 50000000;
  enum Phase { kDown, kLifted, kGone, kPhases };
  struct Count {
    uint32_t frames = 0, late = 0;
  };

  static Phase of(uint64_t now, bool down, uint64_t lifted_at) {
    if (down) return kDown;
    return lifted_at && now >= lifted_at && now - lifted_at < kLiftNs ? kLifted : kGone;
  }
  void frame(Phase p, bool late) {
    ++count_[p].frames;
    count_[p].late += late;
  }
  const Count& operator[](Phase p) const { return count_[p]; }
  void clear() { *this = {}; }

 private:
  Count count_[kPhases];
};

}  // namespace idroid
