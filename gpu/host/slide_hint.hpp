// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stdint.h>

#include <algorithm>

// The target iOS's own threads are held to while pictures follow one another (--slide-hint).
//
// An app's main thread, the compositor and the GPU each take a part of the same refresh, but the
// guest's session is otherwise held to three quarters of one alone: SpringBoard's 3.8 ms a frame
// is not even told of, and the CPUs stay slow for the 11 ms of a late one (**measured**, XRING O3,
// v76). While a run of frames lasts the target is three eighths of the refresh; what is reported
// stays the time that was taken. A run ends with the first gap, so an idle screen asks nothing.
//
// Whether that helps depends on the phone's power HAL and its caps. So it is tried first: seconds
// of sliding alternate between the two targets, and the closer one stays, until the host's end,
// only where the main thread's frames took clearly less CPU time under it.
class SlideHint {
 public:
  enum class State { kTrying, kOn, kOff };

  // At each report: `active` where the frame followed the last at a frame's pace. Whether the
  // closer target holds from now on.
  bool frame(int64_t now, bool active) {
    if (!active) {
      run_ = 0;
      return false;
    }
    if (++run_ < kRun) return false;
    if (run_ == kRun) window_at_ = now;
    if (state_ != State::kTrying) return state_ == State::kOn;
    if (now - window_at_ >= kWindowNs) {
      close_ = !close_;
      window_at_ = now;
    }
    return close_;
  }

  // The main thread's CPU time for a frame drawn in `period`. True once the trial is decided.
  bool sample(int64_t now, int64_t cpu, int64_t period) {
    if (state_ != State::kTrying || run_ < kRun || cpu <= 0 || now - window_at_ < kSettleNs) return false;
    Arm& arm = arms_[close_];
    // One long stall must not decide it.
    arm.cpu += std::min(cpu, 2 * period);
    arm.late += cpu > period / 2;
    ++arm.frames;
    if (arms_[0].frames < kFrames || arms_[1].frames < kFrames) return false;
    state_ = mean_us(true) * 100 <= mean_us(false) * kKeepPercent ? State::kOn : State::kOff;
    return true;
  }

  State state() const { return state_; }
  int64_t mean_us(bool close) const {
    const Arm& arm = arms_[close];
    return arm.frames ? arm.cpu / arm.frames / 1000 : 0;
  }
  unsigned frames(bool close) const { return arms_[close].frames; }
  unsigned heavy(bool close) const { return arms_[close].late; }

  static constexpr int kRun = 6;
  static constexpr int64_t kWindowNs = 1000000000;
  static constexpr int64_t kSettleNs = 200000000;  // the clocks follow a new target in this time
  static constexpr unsigned kFrames = 1000;        // of each target: about 25 s of sliding in all
  static constexpr int64_t kKeepPercent = 95;

 private:
  struct Arm {
    int64_t cpu = 0;
    unsigned frames = 0, late = 0;
  };
  State state_ = State::kTrying;
  Arm arms_[2];
  bool close_ = false;
  int run_ = 0;
  int64_t window_at_ = 0;
};
