// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stdint.h>

#include <algorithm>
#include <mutex>

// How long the GPU works for a frame, for the frame's performance hint. The time from the
// compositor's swap to the window's picture leaves most of it out: the compositor's passes run
// before its swap, or while the frame before is shown. A phone's governor then hears of frames
// that take 4 ms and keeps the GPU slow, while each one keeps it busy for longer than a refresh.
// Command buffers of several clients can overlap, so only the time some buffer ran counts, once.
class GpuWork {
 public:
  // A command buffer that ended, by the GPU's start and end on the host's clock. They come from
  // the thread that reads completions, in about the order they ended.
  void ran(uint64_t start, uint64_t end) {
    if (!start || end <= start || end - start >= kSecondNs) return;
    std::lock_guard<std::mutex> hold(lock_);
    start = std::max(start, last_end_);
    if (end <= start) return;
    busy_ += end - start;
    last_end_ = end;
  }

  // The GPU's time a frame, at a frame's report: the mean of the last kFrames reports, since a
  // completion can be read just before one frame's report or just after it. 0 until there are as
  // many, and again after a rest.
  int64_t frame(int64_t now) {
    std::lock_guard<std::mutex> hold(lock_);
    const uint64_t busy = busy_;
    busy_ = 0;
    const bool rested = last_frame_ < 0 || now - last_frame_ > kRestNs;
    last_frame_ = now;
    if (rested) {  // what ran meanwhile is no frame's
      count_ = 0;
      return 0;
    }
    frames_[count_++ % kFrames] = busy;
    if (count_ < kFrames) return 0;
    uint64_t sum = 0;
    for (uint64_t ns : frames_) sum += ns;
    return static_cast<int64_t>(sum / kFrames);
  }

 private:
  static constexpr uint64_t kSecondNs = 1000000000;
  static constexpr int64_t kRestNs = 100000000;
  static constexpr unsigned kFrames = 4;

  std::mutex lock_;
  uint64_t busy_ = 0, last_end_ = 0;
  uint64_t frames_[kFrames]{};
  unsigned count_ = 0;
  int64_t last_frame_ = -1;
};
