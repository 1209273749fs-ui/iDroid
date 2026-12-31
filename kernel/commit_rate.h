// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <new>

namespace idroid {

// How often a program hands the compositor a transaction, for the log. A display that is drawn at
// every refresh while a video of 30 pictures a second plays has somebody who asks for it: a
// program that commits at every refresh, or an animation that the compositor runs by itself, which
// commits nothing. The count of each program helps to tell the two apart. It is of messages, not
// of frames: several can make one frame, and one can start an animation that makes hundreds.
//
// The compositor's clients send it messages with these ids (QuartzCore's CA::Render::Encoder and
// Server; measured on 27.2.1).
constexpr bool is_transaction(uint32_t id) { return id >= 40002 && id <= 40005; }

class CommitRate {
 public:
  static constexpr uint64_t kWindow = 5000000000ull;
  static constexpr uint32_t kFew = 100;    // in a window: not worth a line
  static constexpr uint32_t kLines = 200;  // of one program
  struct Line {
    uint32_t count = 0;  // 0: nothing to say, which is not that nothing was sent
    uint32_t by_id[4] = {};
    uint32_t elsewhere = 0;  // of them, not to `to`: another service that uses the same ids
    uint32_t missed = 0;     // more, which two threads sent at once
    int32_t to = 0;          // whose port the first of them went to
    uint64_t ns = 0;         // from the first to the last: less than the window after a pause
  };
  // A message that was handed over at `now` to a port of task `to`. The line is of the window
  // that ended before it.
  Line sent(uint32_t id, int32_t to, uint64_t now) {
    Line line;
    // Never waited for: the count is not worth a sender's time.
    std::unique_lock<std::mutex> hold(lock_, std::try_to_lock);
    if (!hold.owns_lock()) return missed_.fetch_add(1, std::memory_order_relaxed), line;
    // Two threads' clocks were read before the lock, and can come in the other order.
    if (now_.count && now < last_) now = last_;
    if (now_.count && now - since_ >= kWindow) {
      if (now_.count >= kFew && lines_ < kLines) {
        line = now_, ++lines_;
        line.ns = last_ - since_;
        line.missed = missed_.exchange(0, std::memory_order_relaxed);
      }
      now_ = {};
    }
    if (!now_.count++) since_ = now, now_.to = to;
    if (is_transaction(id)) ++now_.by_id[id - 40002];
    if (to != now_.to) ++now_.elsewhere;
    last_ = now;
    return line;
  }

 private:
  std::mutex lock_;
  std::atomic<uint32_t> missed_{0};
  uint64_t since_ = 0, last_ = 0;
  Line now_;
  uint32_t lines_ = 0;
};

}  // namespace idroid
