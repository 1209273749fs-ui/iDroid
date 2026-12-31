// SPDX-License-Identifier: GPL-3.0-or-later

// The threads that make the frames, on the CPUs that are fast enough, while a finger moves
// something and until what its lift started has settled.
//
// **Measured** on an XRING O3 while the App Store's product page was scrolled for 20 s: all 60
// stops of 14 to 80 ms were the App Store's main thread at work without a pause (laying out
// cells, and UIKit's prefetching of the next ones). It did 70% of its work on the middle four
// CPUs, which the phone holds at 2.54 GHz and which were 61% busy, so that others also took its
// CPU 2000 times; the two prime ones may reach 3.1 to 3.9 GHz and stood idle for two thirds of
// the time. The compositor did 27% of its own on the efficiency CPUs.
//
// home_cores.h does the same for SpringBoard with a thread that watches. An app that is not in
// front is suspended and must not be woken by each touch, so here the thread moves itself, at its
// first trap after the touch (launch_boost.h has the parts). Only the window's end is shared.
#pragma once

#include <fcntl.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "cpu_topo.h"
#include "launch_boost.h"
#include "motion.h"

namespace idroid::frame_cores {

inline std::atomic<uint32_t>* until;  // in the shared arena; null: off (--no-frame-cores)
constexpr uint32_t kWindowMs = 2500;   // a list that was flicked slides on this long
constexpr uint32_t kRefreshMs = 500;   // moves renew the window this often, not each one
constexpr int64_t kLookAgainNs = 5'000'000'000;  // heat may have slowed the fast CPUs since

constexpr int64_t kAskAgainNs = 4'000'000'000;  // a helper's placement is told again after this long
constexpr int64_t kCheckNs = 100'000'000;        // the time a helper has before its work is looked at
constexpr int kQuickTries = 20;                  // then at kLookAgainNs

enum class Who : uint8_t { kNone = 0, kApp, kCompositor, kGivesBack };
inline thread_local Who t_who = Who::kNone;
inline thread_local uint32_t t_seen = 0;
inline thread_local int64_t t_placed_ns = 0;
inline thread_local int64_t t_refused_ns = 0;  // the host gave neither us nor a helper the CPUs

// The placement a helper with root makes for this thread (motion::tell_cores). `lent` from the first
// asking until the thread is seen on other CPUs again: a word may be lost, and the helper may end.
struct Asked {
  bool lent = false;
  bool on = false;     // it is still wanted
  bool given = false;  // and was seen
  bool returned = false;  // the helper has been told of its end
  int tries = 0;
  int64_t until_ns = 0, told_ns = 0;
  cpu_set_t saved{}, fast{};
};
inline thread_local Asked t_asked;

inline uint64_t bits(const cpu_set_t& set) {
  uint64_t m = 0;
  for (int c = 0; c < 64; ++c)
    if (CPU_ISSET(c, &set)) m |= uint64_t{1} << c;
  return m;
}
inline motion::Told (*tell_cores)(int32_t, uint64_t, uint64_t) = motion::tell_cores;  // (tests take its place)

// When the calling thread began, in the host's ticks: field 22 of its stat, after a name with anything in it.
inline uint64_t began() {
  static thread_local uint64_t value = 0;
  static thread_local int32_t of = 0;
  const int32_t tid = gettid();
  if (of == tid) return value;
  value = 0;
  char path[48], buf[768];
  snprintf(path, sizeof path, "/proc/self/task/%d/stat", tid);
  const int fd = open(path, O_RDONLY | O_CLOEXEC);
  if (fd < 0) return 0;
  const ssize_t n = read(fd, buf, sizeof buf - 1);
  close(fd);
  if (n <= 0) return 0;
  buf[n] = 0;
  const char* p = strrchr(buf, ')');
  for (int field = 2; p && field < 22; ++field) p = strchr(p + 1, ' ');
  if (!p) return 0;
  of = tid;
  return value = strtoull(p + 1, nullptr, 10);
}

inline bool read_cpus(cpu_set_t* now_has) {
  return launch_boost::seams().getaffinity(0, sizeof *now_has, now_has) == 0;
}

// The CPUs back, until the thread is seen without the fast ones: whoever gave it others has the say.
// A word that asked for the fast ones may still be on its way, so one that ends it goes first.
inline void give_back(int64_t now) {
  Asked& a = t_asked;
  if (a.on) a.on = false, a.returned = false, a.tries = 0, a.told_ns = 0;
  if (a.told_ns && now - a.told_ns < (a.tries < kQuickTries ? kCheckNs : kLookAgainNs)) return;
  cpu_set_t now_has{};
  if (a.returned && read_cpus(&now_has) && !CPU_EQUAL(&now_has, &a.fast)) {
    a = {};
    if (t_who == Who::kGivesBack) t_who = Who::kNone;
    return;
  }
  a.told_ns = now;
  ++a.tries;
  const motion::Told told = tell_cores(gettid(), began(), bits(a.saved));
  // A pipe that nobody reads holds no word either.
  if (told != motion::Told::kFull) a.returned = true;
  if (told == motion::Told::kNobody) launch_boost::seams().setaffinity(0, sizeof a.saved, &a.saved);
}

// Before a fork or another program: what comes after would keep the CPUs. Waits a moment for them.
inline void give_back_now() {
  if (!t_asked.lent) return;
  for (int i = 0; i < 60 && t_asked.lent; ++i) {
    give_back(launch_boost::seams().now_ns());
    if (t_asked.lent) usleep(2000);
  }
}

// What a thread that this one makes has to put right as it begins, as it inherits the CPUs.
struct Inherited {
  bool lent = false;
  cpu_set_t saved{}, fast{};
};
inline Inherited to_inherit() { return {t_asked.lent, t_asked.saved, t_asked.fast}; }
inline void begin_thread(const Inherited& from) {
  cpu_set_t now_has{};
  if (!from.lent || !read_cpus(&now_has) || !CPU_EQUAL(&now_has, &from.fast)) return;
  launch_boost::seams().setaffinity(0, sizeof from.saved, &from.saved);
  if (!read_cpus(&now_has) || !CPU_EQUAL(&now_has, &from.fast)) return;
  t_asked.lent = true;
  t_asked.saved = from.saved;
  t_asked.fast = from.fast;
  if (t_who == Who::kNone) t_who = Who::kGivesBack;
}

constexpr uint32_t remaining(uint32_t end, uint32_t now) {
  const uint32_t left = end - now;  // milliseconds wrap
  return end && left <= kWindowMs ? left : 0;
}

// Every phase: a cancelled touch too, as the Home gesture takes it from the app and animates.
inline void on_touch(uint32_t phase, uint32_t now) {
  if (!until) return;
  if (phase == 1 && remaining(until->load(std::memory_order_relaxed), now) + kRefreshMs >= kWindowMs) return;
  until->store(now + kWindowMs ? now + kWindowMs : 1, std::memory_order_relaxed);
}

// An app gets the prime CPUs, with SpringBoard's main thread. The compositor gets every CPU but the
// efficiency ones: as an app opens there are three such threads, and only two prime CPUs.
inline bool choose(Who who, const cpu_topo::Info& info, const cpu_set_t& allowed, cpu_set_t* fast) {
  if (who == Who::kApp) return home_cores::choose(info, allowed, fast);
  if (!info.heterogeneous) return false;
  CPU_AND(fast, &allowed, &info.p_mask);
  return CPU_COUNT(fast) >= 2 && !CPU_EQUAL(fast, &allowed);
}

struct CpuText { char text[96]; };
inline CpuText cpu_text(const cpu_set_t& set) {  // as "4-7,9"
  CpuText t{};
  size_t n = 0;
  for (int c = 0; c < CPU_SETSIZE && n + 16 < sizeof t.text; ++c) {
    if (!CPU_ISSET(c, &set)) continue;
    const int first = c;
    while (c + 1 < CPU_SETSIZE && CPU_ISSET(c + 1, &set)) ++c;
    n += static_cast<size_t>(snprintf(t.text + n, sizeof t.text - n, first == c ? "%s%d" : "%s%d-%d", n ? "," : "", first, c));
  }
  return t;
}

// Asks the helper for `fast`, or again. A word says no more than that it was sent.
inline bool ask(int64_t now) {
  Asked& a = t_asked;
  a.told_ns = now;
  return tell_cores(gettid(), began(), bits(a.fast)) != motion::Told::kNobody;
}

inline bool held_back(const cpu_set_t& fast, const cpu_set_t& all) {  // by heat
  cpu_set_t other{};
  CPU_XOR(&other, &all, &fast);
  const auto faster = launch_boost::seams().p_faster_now;
  return faster && !faster(fast, other);
}

inline void log_cpus(const char* what) {
  cpu_set_t now_has{};
  read_cpus(&now_has);
  logf("frame-cores: pid %d tid %d %s: CPUs %s %s, it has %s", getpid(), gettid(),
       t_who == Who::kApp ? "app" : "compositor", cpu_text(t_asked.fast).text, what, cpu_text(now_has).text);
}

// During a touch, for a thread that a helper places.
inline void keep_asked(int64_t now, int64_t limit) {
  static thread_local bool said_given = false, said_not = false;
  Asked& a = t_asked;
  if (t_refused_ns && now - t_refused_ns < kLookAgainNs) return give_back(now);
  a.until_ns = a.on ? std::max(a.until_ns, now + limit) : now + limit;
  if (a.on) {
    const int64_t since = now - a.told_ns;
    if (!a.given && since >= kCheckNs) {
      cpu_set_t now_has{};
      a.given = read_cpus(&now_has) && CPU_EQUAL(&now_has, &a.fast);
      bool& said = a.given ? said_given : said_not;
      if (!said) said = true, log_cpus(a.given ? "given by the helper" : "asked for and not given");
    }
    if (since < (a.given ? kAskAgainNs : kCheckNs)) return;
  }
  // HyperOS may have put its own back, a word may be lost, or heat slowed the fast CPUs.
  if (held_back(a.fast, a.saved) || !ask(now)) {
    t_refused_ns = now;
    return give_back(now);
  }
  if (!a.on) a.given = false;
  a.on = true;
}

// At a trap of such a thread. A load and a comparison unless there was a touch since.
inline void look(const cpu_topo::Info& info = cpu_topo::info()) {
  if (!until) return;
  const uint32_t end = until->load(std::memory_order_relaxed);
  const uint32_t left = end == t_seen || t_who == Who::kGivesBack ? 0 : remaining(end, motion::now_ms());
  t_seen = end;
  Asked& a = t_asked;
  if (!left) {
    if (!a.lent) return;
    const int64_t now = launch_boost::seams().now_ns();
    if (!a.on || now >= a.until_ns) give_back(now);
    return;
  }
  const int64_t now = launch_boost::seams().now_ns();
  if (now - t_placed_ns < kLookAgainNs && launch_boost::extend(left * 1'000'000LL)) return;
  if (a.lent) return keep_asked(now, left * 1'000'000LL);
  if (t_refused_ns && now - t_refused_ns < kLookAgainNs) return;
  cpu_set_t allowed{}, fast{};
  // An app that has just started keeps what is left of its launch window.
  const int64_t limit = std::max<int64_t>(left * 1'000'000LL, launch_boost::left_ns());
  launch_boost::end();  // to see all the CPUs the thread may have
  if (!launch_boost::allowed_cpus(&allowed) || !choose(t_who, info, allowed, &fast)) return;
  if (launch_boost::begin_on(fast, allowed, limit)) {
    if (!t_placed_ns)
      logf("frame-cores: pid %d tid %d %s: CPUs %s of %s", getpid(), gettid(),
           t_who == Who::kApp ? "app" : "compositor", cpu_text(launch_boost::tls_state.fast).text, cpu_text(allowed).text);
    t_placed_ns = now;
    return;
  }
  t_refused_ns = now;
  if (held_back(fast, allowed)) return;
  a.saved = allowed;
  a.fast = fast;
  static thread_local bool said = false;
  const bool sent = ask(now);
  if (!said) said = true, log_cpus(sent ? "refused, the helper is asked" : "refused and no helper");
  if (!sent) {
    a = {};
    return;
  }
  t_refused_ns = 0;
  a.lent = a.on = true;
  a.until_ns = now + limit;
}

// Another program, or a fork's child. One that still has the lent CPUs goes on giving them back.
inline void leave() {
  t_who = Who::kNone;
  t_seen = 0;
  t_placed_ns = t_refused_ns = 0;
  const Inherited from = to_inherit();
  t_asked = {};
  begin_thread(from);
}

}  // namespace idroid::frame_cores
