// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <mutex>

namespace idroid {

// How often a program hands the compositor a transaction, for the log. A display that is drawn at
// every refresh while a video of 30 pictures a second plays has somebody who asks for it: a
// program that commits at every refresh, or an animation that the compositor runs by itself, which
// commits nothing. Only the count of each program tells the two apart.
//
// The compositor's clients send it messages with these ids (QuartzCore's CA::Render::Encoder and
// Server; measured on 27.2.1).
constexpr bool is_transaction(uint32_t id) { return id >= 40002 && id <= 40005; }

class CommitRate {
 public:
  static constexpr uint64_t kWindow = 5000000000ull;
  static constexpr uint32_t kFew = 100;    // in a window: not worth a line
  static constexpr uint32_t kLines = 200;  // of one process
  struct Line {
    uint32_t count = 0;  // 0: nothing to say
    uint64_t ns = 0;
  };
  // A transaction sent at `now`. The line is of the window that ended before it.
  Line sent(uint64_t now) {
    Line line;
    // Never waited for: a child of fork() can find it held by a thread that it does not have.
    std::unique_lock<std::mutex> hold(lock_, std::try_to_lock);
    if (!hold.owns_lock()) return line;
    if (count_ && now - since_ >= kWindow) {
      // A pause makes the window longer than what was in it: up to the last one counts.
      if (count_ >= kFew && lines_ < kLines) line = {count_, last_ - since_}, ++lines_;
      count_ = 0;
    }
    if (!count_++) since_ = now;
    last_ = now;
    return line;
  }

 private:
  std::mutex lock_;
  uint64_t since_ = 0, last_ = 0;
  uint32_t count_ = 0, lines_ = 0;
};

}  // namespace idroid
