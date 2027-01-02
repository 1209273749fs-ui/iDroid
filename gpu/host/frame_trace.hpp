// SPDX-License-Identifier: GPL-3.0-or-later

// Opt-in display request ledger. CLOCK_MONOTONIC stamps; zero means an absent stage.
// Construct only with --trace-frames: no clocks, allocations or logging otherwise.
#pragma once
#include <cstdint>

class FrameTrace {
 public:
  enum Stage { Start, Ready, Locked, Posted, Notified, Returned, End, Count };
  using Now = uint64_t (*)();
  using Say = void (*)(const char*, ...);

  FrameTrace(Say say, Now now, const char* op, uint32_t surface, uint64_t swap_ns,
             uint64_t wait_name = 0, uint64_t wait_value = 0,
             uint64_t release_name = 0, uint64_t release_value = 0)
      : say_(say), now_(now), op_(op), surface_(surface), swap_ns_(swap_ns),
        wait_name_(wait_name), wait_value_(wait_value),
        release_name_(release_name), release_value_(release_value) {
    mark(Start);
  }

  void mark(Stage stage) { stamps_[stage] = now_(); }

  void finish(uint64_t result) {
    mark(End);
    say_("frame: op=%s surface=%u swap_ns=%llu wait=%llu:%llu release=%llu:%llu "
         "seq=%llu state=%s result=%#llx ns=%llu,%llu,%llu,%llu,%llu,%llu,%llu",
         op_, surface_, number(swap_ns_), number(wait_name_), number(wait_value_),
         number(release_name_), number(release_value_), number(seqno), state, number(result),
         number(stamps_[Start]), number(stamps_[Ready]), number(stamps_[Locked]),
         number(stamps_[Posted]), number(stamps_[Notified]), number(stamps_[Returned]), number(stamps_[End]));
  }

  uint64_t seqno = 0;  // control-ring present sequence; surface IDs can be reused
  const char* state = "none";  // none, pending (timed out), drawn, refused

 private:
  static unsigned long long number(uint64_t n) { return static_cast<unsigned long long>(n); }
  Say say_;
  Now now_;
  const char* op_;
  uint32_t surface_;
  uint64_t swap_ns_, wait_name_, wait_value_, release_name_, release_value_;
  uint64_t stamps_[Count]{};
};

// Only for trace-enabled presents. Serialized by present_lock_. A late
// acknowledgement is evidence, never permission to signal or reuse a surface.
class LateCopyTrace {
 public:
  void pending(uint64_t seq, uint64_t expired_ns) {
    slots_[next_] = {seq, expired_ns};
    next_ = (next_ + 1) % 32;
  }
  uint64_t take(uint64_t seq) {
    for (auto& s : slots_) {
      if (s.expired && s.seq == seq) {
        const auto stamp = s.expired;
        s.expired = 0;
        return stamp;
      }
    }
    return 0;
  }
 private:
  struct Entry { uint64_t seq, expired; };
  Entry slots_[32]{};
  unsigned next_ = 0;
};

// kEventWait precedes the next present request on the separate path.
// Capture the initial lock, optional import and actual wait independently.
// No event names, handles or values. Emit only after leaving the host mutex.
class DisplayWaitTrace {
 public:
  explicit DisplayWaitTrace(FrameTrace::Now clock) : clock_(clock), start_(clock()) {}
  void locked() { locked_ = clock_(); }
  void imported() { imported_ = clock_(); }

  void finish(FrameTrace::Say say, uint64_t budget_ms, int32_t status, bool recovery) {
    const uint64_t end = clock_();
    if (!status && end >= start_ && end - start_ < 16000000) return;
    say("display-wait: recovery=%d budget_ms=%llu status=%d ns=%llu,%llu,%llu,%llu",
        int(recovery), number(budget_ms), int(status), number(start_), number(locked_),
        number(imported_), number(end));
  }

 private:
  static unsigned long long number(uint64_t n) { return static_cast<unsigned long long>(n); }
  FrameTrace::Now clock_;
  uint64_t start_, locked_ = 0, imported_ = 0;
};

// The two stages a present request shares with the display's clear (surface 0):
// the present mutex is taken, then the present is posted to the control ring.
// Host::present and Host::present_none record them here, so both paths stamp the
// same stages in the same order.
class PresentStage {
 public:
  explicit PresentStage(FrameTrace* frame) : frame_(frame) {}

  void locked() {
    if (frame_) frame_->mark(FrameTrace::Locked);
  }

  uint64_t posted(uint64_t seqno) {
    if (frame_) {
      frame_->seqno = seqno;
      frame_->mark(FrameTrace::Posted);
    }
    return seqno;
  }

 private:
  FrameTrace* frame_;
};
