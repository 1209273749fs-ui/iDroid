// SPDX-License-Identifier: GPL-3.0-or-later

// While something moves on the screen: from a touch until the animation its lift starts has
// settled. An app's constrained libdispatch work then takes fewer CPUs at once. On an XRING O3
// Photos' decoders held a CPU in a quarter of what the compositor and the Home Screen waited for
// one as apps opened and closed, and all their work came in those seconds. Only the window's end
// crosses process boundaries.
#pragma once

#include <ctime>
#include <cerrno>
#include <pthread.h>
#include <signal.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <atomic>
#include <cstdint>
#include <cstdio>

namespace idroid::motion {

inline std::atomic<uint32_t>* until;  // in the shared arena; null: no window ever
inline std::atomic<uint32_t>* first_until;  // the same, of an app's opening or closing (on_switch)
constexpr uint32_t kSettleMs = 1200;  // an app opens or closes, and a first slide may begin
constexpr uint32_t kRefreshMs = 300;  // moves renew the window this often, not each one
constexpr int kAppWorkers = 3;        // an app's constrained workers at once meanwhile
constexpr uint32_t kSwitchMs = 350;   // most of the way an app's picture moves as it opens or closes
constexpr int kSwitchWorkers = 1;     // and the workers meanwhile

inline uint32_t now_ms() {
  timespec t{};
  clock_gettime(CLOCK_MONOTONIC, &t);
  return static_cast<uint32_t>(t.tv_sec * 1000ull + t.tv_nsec / 1000000);
}
constexpr uint32_t remaining(uint32_t end, uint32_t now) {
  const uint32_t left = end - now;  // milliseconds wrap
  return end && left <= kSettleMs ? left : 0;
}
constexpr uint32_t end_after(uint32_t now) { return now + kSettleMs ? now + kSettleMs : 1; }

// A FIFO beside the panel's socket, on which a helper outside iDroid learns that an app opens or
// closes, one byte a time: on an XRING O3 the GPU's clock took 0.6 s to follow the work, most of
// the animation. Nothing is told where none reads.
inline char switch_fifo[256];
inline char cores_offered[256];
inline char touch_wanted[256];  // while this file stands beside it, the helper is told of touches too
inline void tell_switches(const char* panel_socket) {
  const char* slash = nullptr;
  for (const char* c = panel_socket; c && *c; ++c)
    if (*c == '/') slash = c;
  if (!slash) return;
  const int n = snprintf(switch_fifo, sizeof switch_fifo, "%.*s/switch.fifo", static_cast<int>(slash - panel_socket),
                         panel_socket);
  struct stat st;
  if (n < 0 || n >= static_cast<int>(sizeof switch_fifo) ||
      (mkfifo(switch_fifo, 0600) && (lstat(switch_fifo, &st) || !S_ISFIFO(st.st_mode))))
    switch_fifo[0] = 0;
  snprintf(cores_offered, sizeof cores_offered, "%.*s/switch.cores", static_cast<int>(slash - panel_socket), panel_socket);
  snprintf(touch_wanted, sizeof touch_wanted, "%.*s/switch.touch", static_cast<int>(slash - panel_socket), panel_socket);
}
enum class Told { kSent, kNobody, kFull };  // nobody reads, or not for now
inline Told tell(const char* word, size_t size) {
  if (!switch_fifo[0]) return Told::kNobody;
  const int fd = ::open(switch_fifo, O_WRONLY | O_NONBLOCK | O_CLOEXEC);  // ENXIO: none reads
  if (fd < 0) return errno == ENXIO || errno == ENOENT ? Told::kNobody : Told::kFull;
  // A reader that has just ended raises SIGPIPE, which is not the guest's.
  sigset_t pipe_sig, old, waits;
  sigemptyset(&pipe_sig);
  sigaddset(&pipe_sig, SIGPIPE);
  pthread_sigmask(SIG_BLOCK, &pipe_sig, &old);
  sigpending(&waits);
  const ssize_t n = ::write(fd, word, size);  // whole or not at all
  const int error = errno;
  if (n < 0 && error == EPIPE && !sigismember(&waits, SIGPIPE)) {
    const timespec none{};
    sigtimedwait(&pipe_sig, nullptr, &none);
  }
  pthread_sigmask(SIG_SETMASK, &old, nullptr);
  const Told r = n == static_cast<ssize_t>(size) ? Told::kSent : error == EPIPE ? Told::kNobody : Told::kFull;
  ::close(fd);
  return r;
}
// Where it is full, the reader has enough to go by. "h" says first that this one leaves an app: the
// helper takes an endless run of taps for a game, which is over then. One that knows no "h" passes
// over it.
inline void tell_switch(bool home) { home ? tell("h\ns\n", 4) : tell("s\n", 2); }

// A finger that slides in over an edge (Control Center, the notifications, the way home), as it begins
// and as it lifts. The helper gives these the whole clock however many taps came before. Said after
// the "s", with which the helper may let go.
inline void tell_edge() { tell("e\n", 2); }
constexpr float kEdgeTravel = 0.02f;  // of the screen, inwards: what begins one
// From (x, y) in the rim, rim_x and rim_y wide: away from that edge, more than along it.
constexpr bool edge_begins(float x, float y, float rim_x, float rim_y, float dx, float dy) {
  const float in_x = x < rim_x ? dx : x > 1 - rim_x ? -dx : 0, in_y = y < rim_y ? dy : y > 1 - rim_y ? -dy : 0;
  return (in_x > kEdgeTravel && in_x >= (dy < 0 ? -dy : dy)) || (in_y > kEdgeTravel && in_y >= (dx < 0 ? -dx : dx));
}

// The CPUs of a thread of ours, from a helper with root (which puts switch.cores beside the pipe): on
// HyperOS 4 the main thread of an app or of SpringBoard keeps CPUs 4-9 whatever this program asks
// for, while the same call by root holds (V2.0.8_DIAG). They are lent until a moment that the word
// names: the helper takes them back then by itself, and does nothing for a word that it reads later.
// So a word that is lost, late or alone of its pair leaves no thread where it was not meant to stay.
struct Lend {
  bool place;            // or give back
  int32_t tid;
  uint64_t began;        // of the thread, whose number another may have since
  uint64_t fast, saved;  // CPUs
  uint32_t for_ms;       // from now, for a place
};
inline Told tell_cores(const Lend& w) {
  if (!switch_fifo[0] || access(cores_offered, F_OK)) return Told::kNobody;
  timespec now{};
  clock_gettime(CLOCK_BOOTTIME, &now);  // that of /proc/uptime, in its hundredths
  const long long end = now.tv_sec * 100LL + now.tv_nsec / 10'000'000 + w.for_ms / 10;
  char word[112];
  const int n = snprintf(word, sizeof word, "%c %d %llx %llx %llu %lld\n", w.place ? 'p' : 'r', w.tid,
                         static_cast<unsigned long long>(w.fast), static_cast<unsigned long long>(w.saved),
                         static_cast<unsigned long long>(w.began), end);
  return tell(word, static_cast<size_t>(n));
}
// After some seconds of rest an XRING O3's GPU stands at 119 to 238 MHz, and the first frames of a
// slide took three times what they take at its full clock, all of a scroll more than twice.
inline void tell_touch() {
  if (switch_fifo[0] && !access(touch_wanted, F_OK)) tell("t\n", 2);  // a helper that knows no "t" takes it for an "s"
}
// The display's pictures come later and later (kernel/display_backlog.h): the clock the helper holds
// for this touch is too low. Said again while it lasts, no more than once in kBehindMs.
constexpr uint32_t kBehindMs = 50;
inline void tell_behind() {
  static uint32_t last = 0;  // the display's own thread's
  const uint32_t now = now_ms();
  if (!switch_fifo[0] || (last && now - last < kBehindMs)) return;
  last = now ? now : 1;
  if (!access(touch_wanted, F_OK)) tell("b\n", 2);  // one that knows no "b" passes over it
}
// A touch's phase (0 down, 1 moves, 2 lifted, 3 cancelled) or the Home button. Each may start or
// carry on an animation, a cancelled one too: the Home gesture takes the touch from the app.
inline void on_touch() {
  if (!until) return;
  const uint32_t now = now_ms();
  if (remaining(until->load(std::memory_order_relaxed), now) + kRefreshMs >= kSettleMs) return;
  until->store(end_after(now), std::memory_order_relaxed);
  tell_touch();
}
inline void on_lift() {
  if (!until) return;
  until->store(end_after(now_ms()), std::memory_order_relaxed);
  tell_touch();
}
// A lift that opens or closes an app, as far as the touch tells: a tap, or a finger that came in
// over an edge. Not a flick: a list that slides on needs its pictures decoded at once.
inline void on_switch(bool home = false) {
  if (!first_until) return;
  const uint32_t end = now_ms() + kSwitchMs;
  first_until->store(end ? end : 1, std::memory_order_relaxed);
  tell_switch(home);
}
constexpr uint32_t kTapMs = 300;
constexpr float kTapTravel = 0.02f;  // of the screen's width or height
constexpr bool switches(bool from_edge, uint32_t held_ms, float dx, float dy) {
  return from_edge || (held_ms < kTapMs && dx < kTapTravel && dx > -kTapTravel && dy < kTapTravel && dy > -kTapTravel);
}
// Up from the bottom edge and lifted, not taken back: the way home. A game's notes at the other edges,
// Control Center and a swipe back are none. With the screen turned the bottom is another edge, and
// this says nothing: the helper then takes a rest of 10 s for the end of a game.
constexpr bool swiped_home(bool from_bottom, uint32_t phase, float dy) { return from_bottom && phase == 2 && dy <= -0.05f; }
inline uint32_t switching_ms() {
  return first_until ? remaining(first_until->load(std::memory_order_relaxed), now_ms()) : 0;
}
// Milliseconds to wait before asking again whether more workers may run, 0 where all may. No longer
// than an app's opening: another process starts that window, which may end before the one that a
// thread already waits for.
inline uint32_t next_look_ms() {
  if (const uint32_t first = switching_ms()) return first;
  const uint32_t left = until ? remaining(until->load(std::memory_order_relaxed), now_ms()) : 0;
  return left > kSwitchMs ? kSwitchMs : left;
}
inline bool now_moving() {
  return until && remaining(until->load(std::memory_order_relaxed), now_ms());
}

// The runnable constrained workers a process may have: `cap` as ever, fewer (`moving_cap`, 0 for a
// process that is not held) while something moves, but not for a request of what draws. At least
// one: nothing may wait for the window's end to run at all.
constexpr int workers(int cap, int moving_cap, bool moving, bool draws) {
  return !moving_cap || !moving || draws || cap <= moving_cap ? cap : moving_cap < 1 ? 1 : moving_cap;
}

}  // namespace idroid::motion
