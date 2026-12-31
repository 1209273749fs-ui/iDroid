// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <string>

namespace idroid::one_system {

// Two systems on one Data volume ruin it. The app looks for the last one's processes before it
// starts another (Kernel.awaitEnd), but only among those it may see, and only where it is what
// starts the system. This is the kernel's own answer: a lock on a file beside the root, which the
// first process takes and never lets go of. A guest process is a fork of it (and an exec of the
// guest is none of the host's), so each holds the same lock, out of the guest's reach
// (fileport::keep_lock), and it is free once the last of them has ended, however it ended.
//
// A killed process can be held in the kernel for a long time (frozen, or waiting for the disk) and
// holds the lock too, though it runs none of its code again. Such a lock cannot be taken. With
// `past_killed` the file is replaced by a new one that is locked, so that a third system meets
// this one's lock: but only if every process that has the old file open is seen to be killed.
enum class Taken { kYes, kPast, kHeld, kNoLock };

namespace detail {

inline std::string link_of(const std::string& at) {
  char to[4096];
  const ssize_t n = readlink(at.c_str(), to, sizeof to);
  return n > 0 ? std::string(to, static_cast<size_t>(n)) : std::string();
}

inline std::string text_of(const std::string& at) {
  std::string all;
  const int fd = open(at.c_str(), O_RDONLY | O_CLOEXEC);
  if (fd < 0) return all;
  char part[4096];
  ssize_t n;
  while ((n = read(fd, part, sizeof part)) > 0 || (n < 0 && errno == EINTR))
    if (n > 0) all.append(part, static_cast<size_t>(n));
  close(fd);
  return all;
}

inline bool is_number(const char* s) {
  if (!*s) return false;
  for (; *s; ++s)
    if (*s < '0' || *s > '9') return false;
  return true;
}

// Whether a thread will run none of its program again: it is on its way out (PF_EXITING), a
// zombie, or has the kill waiting for it, which it takes before it returns from the kernel.
inline bool thread_is_killed(const std::string& dir) {
  const std::string stat = text_of(dir + "/stat");
  const size_t paren = stat.rfind(')');
  char state = 0;
  unsigned long flags = 0;
  if (paren != std::string::npos &&
      sscanf(stat.c_str() + paren + 1, " %c %*d %*d %*d %*d %*d %lu", &state, &flags) == 2 &&
      (strchr("ZXx", state) || (flags & 4)))
    return true;
  const std::string status = text_of(dir + "/status");
  for (const char* of : {"\nSigPnd:", "\nShdPnd:"}) {
    const size_t at = status.find(of);
    if (at != std::string::npos && (strtoull(status.c_str() + at + 8, nullptr, 16) >> 8 & 1)) return true;  // SIGKILL
  }
  // One that is gone by now is no matter either.
  return access(dir.c_str(), F_OK) != 0 && errno == ENOENT;
}

inline bool (*is_killed)(const std::string&) = thread_is_killed;  // (a test's own)

// Whether each of this user's processes that has `file` open is killed, and there is one: somebody
// holds the lock, so where none is seen, what this process may see is not enough to go by.
// (Another user's cannot open the file, which is 0600.)
inline bool holders_are_killed(const std::string& file) {
  DIR* procs = opendir("/proc");
  if (!procs) return false;
  bool all = true, any = false;
  while (dirent* p = all ? readdir(procs) : nullptr) {
    if (!is_number(p->d_name) || atoi(p->d_name) == getpid()) continue;
    const std::string dir = std::string("/proc/") + p->d_name;
    // (Not the directory's owner: that is root for a process that may not be looked into.)
    const std::string status = text_of(dir + "/status");
    const size_t uid = status.find("\nUid:");
    if (uid == std::string::npos || strtoul(status.c_str() + uid + 5, nullptr, 10) != getuid()) continue;
    bool holds = false;
    if (DIR* fds = opendir((dir + "/fd").c_str())) {
      while (dirent* f = holds ? nullptr : readdir(fds))
        holds = is_number(f->d_name) && link_of(dir + "/fd/" + f->d_name) == file;
      closedir(fds);
    }
    // One that may not be looked into is the app or another of its own programs, which never had the
    // file: Android starts those as "not dumpable", and a system's processes are forks of this one.
    if (!holds) continue;
    any = true;
    DIR* threads = opendir((dir + "/task").c_str());
    if (!threads) {
      all = errno == ENOENT;
      continue;
    }
    while (dirent* t = all ? readdir(threads) : nullptr)
      if (is_number(t->d_name)) all = is_killed(dir + "/task/" + t->d_name);
    closedir(threads);
  }
  closedir(procs);
  return all && any;
}

inline int lock_file(const std::string& path, int more = 0) {
  return open(path.c_str(), O_CREAT | O_RDWR | O_CLOEXEC | O_NOFOLLOW | more, 0600);
}

// One try. The turn, a lock held only for the try, keeps another starter from meeting the file
// while it is being replaced.
inline Taken attempt(const std::string& path, bool past_killed, int at_least, int* out) {
  const int turn = lock_file(path + ".turn");
  if (turn < 0) return Taken::kNoLock;
  struct Close {
    int fd;
    ~Close() { const int err = errno; if (fd >= 0) close(fd); errno = err; }
  } turn_closes{turn};
  if (flock(turn, LOCK_EX | LOCK_NB)) return errno == EWOULDBLOCK || errno == EINTR ? Taken::kHeld : Taken::kNoLock;
  const int low = lock_file(path);
  if (low < 0) return Taken::kNoLock;
  Close low_closes{low};
  int locked = low;
  Taken how = Taken::kYes;
  Close fresh{-1};
  if (flock(low, LOCK_EX | LOCK_NB)) {
    if (errno == EINTR) return Taken::kHeld;
    if (errno != EWOULDBLOCK) return Taken::kNoLock;
    const std::string name = link_of("/proc/self/fd/" + std::to_string(low));
    if (!past_killed || name.empty() || !holders_are_killed(name)) return Taken::kHeld;
    const std::string next = path + ".next";
    unlink(next.c_str());
    fresh.fd = locked = lock_file(next, O_EXCL);
    if (locked < 0 || flock(locked, LOCK_EX | LOCK_NB) || rename(next.c_str(), path.c_str())) return Taken::kHeld;
    how = Taken::kPast;
  }
  const int fd = fcntl(locked, F_DUPFD_CLOEXEC, at_least);  // the same lock, which outlives `locked`
  if (fd < 0) return Taken::kNoLock;
  if (out) *out = fd;
  return how;
}

}  // namespace detail

// Takes the lock of the system in `root`, waiting up to `wait_ms` for the one before to end.
// kPast: that one is killed and still there (above). kHeld: it has not ended. kNoLock: there is no
// such file to be made, with errno; not a reason not to start. `out` gets the descriptor, at
// `at_least` or above; it is left open.
inline Taken take(const char* root, int wait_ms, int at_least, bool past_killed, int* out = nullptr) {
  std::string path(root);
  while (path.size() > 1 && path.back() == '/') path.pop_back();
  path += ".in-use";
  const auto now_ms = [] {
    timespec t{};
    clock_gettime(CLOCK_MONOTONIC, &t);
    return static_cast<int64_t>(t.tv_sec) * 1000 + t.tv_nsec / 1000000;
  };
  const int64_t until = now_ms() + wait_ms;
  for (;;) {
    const Taken taken = detail::attempt(path, past_killed, at_least, out);
    if (taken != Taken::kHeld || now_ms() >= until) return taken;
    timespec nap = {0, 20 * 1000 * 1000};
    nanosleep(&nap, nullptr);
  }
}

}  // namespace idroid::one_system
