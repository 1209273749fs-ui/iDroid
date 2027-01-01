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

#include <algorithm>
#include <string>
#include <vector>

namespace idroid::one_system {

// Two systems on one Data volume ruin it. The app looks for the last one's processes before it
// starts another (Kernel.awaitEnd), but only among those it may see, and only where it is what
// starts the system. This is the kernel's own answer: a lock on a file beside the root, which the
// first process takes and never lets go of. A guest process is a fork of it (and an exec of the
// guest is none of the host's), so each holds the same lock, out of the guest's reach
// (fileport::keep_lock), and it is free once the last of them has ended, however it ended.
//
// A killed process can be held in the kernel for a long time as it ends (in the GPU's driver, say)
// and holds the lock too, though it is past its last system call. Such a lock cannot be taken. With
// `past_ended` the file is replaced by a new one that is locked, so that a third system meets
// this one's lock: but only if every process that has the old file open is seen to be that far. One
// that is killed and still inside a system call may be writing: it is waited for.
//
// kFailed: there was a lock and it could not be had or kept: no reason to start either.
enum class Taken { kYes, kPast, kHeld, kNoLock, kFailed };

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
  if (n < 0) all.clear();  // a part of it says nothing
  close(fd);
  return all;
}

inline bool is_number(const char* s) {
  if (!*s) return false;
  for (; *s; ++s)
    if (*s < '0' || *s > '9') return false;
  return true;
}

// The names in a directory that are numbers; false where they could not all be read.
inline bool numbers_in(const std::string& at, std::vector<std::string>* out) {
  DIR* d = opendir(at.c_str());
  if (!d) return false;
  errno = 0;
  while (dirent* e = readdir(d)) {
    if (is_number(e->d_name)) out->push_back(e->d_name);
    errno = 0;
  }
  const int err = errno;
  closedir(d);
  return errno = err, err == 0;
}

inline bool is_gone(const std::string& dir) { return access(dir.c_str(), F_OK) != 0 && errno == ENOENT; }

// Whether a thread runs its program no more: it is a zombie or on its way out (PF_EXITING, which
// do_exit sets). What the kernel does for it then, such as to let go of its files, may go on. A kill
// that only waits for it is not enough: it is taken when the call it is in is over, and that may
// be a write.
inline bool thread_has_ended(const std::string& dir) {
  const std::string stat = text_of(dir + "/stat");
  const size_t paren = stat.rfind(')');
  char state = 0;
  unsigned long flags = 0;
  if (paren != std::string::npos &&
      sscanf(stat.c_str() + paren + 1, " %c %*d %*d %*d %*d %*d %lu", &state, &flags) == 2)
    return strchr("ZXx", state) || (flags & 4);
  return is_gone(dir);
}
inline bool (*has_ended)(const std::string&) = thread_has_ended;  // (a test's own)

// The file name a process was started by, from its command line.
inline std::string program_of(const std::string& dir) {
  std::string name = text_of(dir + "/cmdline");
  name.resize(strlen(name.c_str()));
  const size_t slash = name.rfind('/');
  return slash == std::string::npos ? name : name.substr(slash + 1);
}

// This process and those it comes from, up to the first: none is a fork of an earlier system.
inline std::vector<int> own_line() {
  std::vector<int> line;
  for (int pid = getpid(); pid > 0 && line.size() < 64;) {
    line.push_back(pid);
    const std::string status = text_of("/proc/" + std::to_string(pid) + "/status");
    const size_t at = status.find("\nPPid:");
    pid = at == std::string::npos ? 0 : atoi(status.c_str() + at + 6);
  }
  return line;
}

// Whether each of this user's processes that has `file` open has ended so far, and one was seen to
// have it: somebody holds the lock, so where none is seen, what this process may see is not enough to
// go by. One that may have it, as it cannot be looked into and goes by this program's name or by
// none, has to have ended too but is not the one seen. (Another user's cannot open the file,
// which is 0600.)
inline bool holders_have_ended(const std::string& file) {
  std::vector<std::string> procs;
  if (!numbers_in("/proc", &procs)) return false;
  const std::vector<int> line = own_line();
  bool any = false;
  for (const std::string& pid : procs) {
    if (std::find(line.begin(), line.end(), atoi(pid.c_str())) != line.end()) continue;
    const std::string dir = "/proc/" + pid;
    // (Not the directory's owner: that is root for a process that may not be looked into. Another
    // user's is not shown at all to an app.)
    const std::string status = text_of(dir + "/status");
    const size_t uid = status.find("\nUid:");
    // The app's own processes may not be looked into (Android starts them as "not dumpable"), and
    // other programs of this user's. A system's are forks of this program and go by its name:
    // what a guest's program is called is only the thread's name.
    const auto may_be_ours = [&] {
      const std::string name = program_of(dir);
      return name.empty() || name == program_of("/proc/self");
    };
    bool holds = false, unseen = false;
    if (uid == std::string::npos) {
      if (is_gone(dir) || !may_be_ours()) continue;
      unseen = true;
    } else if (strtoul(status.c_str() + uid + 5, nullptr, 10) != getuid()) {
      continue;
    }
    std::vector<std::string> threads;
    if (!numbers_in(dir + "/task", &threads) || threads.empty()) {
      if (is_gone(dir)) continue;
      return false;
    }
    // By each thread: a process whose first one has ended shows no files as its own.
    for (const std::string& tid : threads) {
      const std::string fd = dir + "/task/" + tid + "/fd";
      std::vector<std::string> fds;
      if (!numbers_in(fd, &fds) && !is_gone(dir + "/task/" + tid)) unseen = true;
      for (const std::string& n : fds) {
        const std::string to = link_of(fd + "/" + n);
        if (to == file) holds = true;
        else if (to.empty() && errno != ENOENT) unseen = true;
      }
      if (holds) break;
    }
    if (holds) any = true;
    else if (!unseen || !may_be_ours()) continue;
    for (const std::string& tid : threads)
      if (!has_ended(dir + "/task/" + tid)) return false;
  }
  return any;
}

inline int lock_file(const std::string& path, int more = 0) {
  return open(path.c_str(), O_CREAT | O_RDWR | O_CLOEXEC | O_NOFOLLOW | more, 0600);
}

// What a lock file that cannot be opened or locked means: too few descriptors or too little memory is
// no property of the place, and no start would go well.
inline Taken no_lock() { return errno == EMFILE || errno == ENFILE || errno == ENOMEM ? Taken::kFailed : Taken::kNoLock; }

// One try. The turn, a lock held only for the try, keeps another starter from meeting the file
// while it is being replaced.
inline Taken attempt(const std::string& path, bool past_ended, int at_least, int* out) {
  const int turn = lock_file(path + ".turn");
  if (turn < 0) return no_lock();
  struct Close {
    int fd;
    ~Close() { const int err = errno; if (fd >= 0) close(fd); errno = err; }
  } turn_closes{turn};
  if (flock(turn, LOCK_EX | LOCK_NB)) return errno == EWOULDBLOCK || errno == EINTR ? Taken::kHeld : no_lock();
  const int low = lock_file(path);
  if (low < 0) return no_lock();
  Close low_closes{low};
  // The descriptor that stays, made before the old file is let go of.
  const auto keep = [&](int from) { return fcntl(from, F_DUPFD_CLOEXEC, at_least); };
  if (flock(low, LOCK_EX | LOCK_NB) == 0) {
    const int fd = keep(low);
    if (fd < 0) return Taken::kFailed;
    if (out) *out = fd;
    return Taken::kYes;
  }
  if (errno == EINTR) return Taken::kHeld;
  if (errno != EWOULDBLOCK) return no_lock();
  const std::string name = link_of("/proc/self/fd/" + std::to_string(low));
  if (!past_ended || name.empty() || !holders_have_ended(name)) return Taken::kHeld;
  const std::string next = path + ".next";
  unlink(next.c_str());
  const Close fresh{lock_file(next, O_EXCL)};
  if (fresh.fd < 0 || flock(fresh.fd, LOCK_EX | LOCK_NB)) return Taken::kFailed;
  const int fd = keep(fresh.fd);
  if (fd < 0) return Taken::kFailed;
  if (rename(next.c_str(), path.c_str())) {
    const int err = errno;
    close(fd);
    return errno = err, Taken::kFailed;
  }
  if (out) *out = fd;
  return Taken::kPast;
}

}  // namespace detail

// Takes the lock of the system in `root`, waiting up to `wait_ms` for the one before to end.
// kPast: that one is at its very end and still there (above). kHeld: it has not ended. kNoLock: there is no
// such file to be made, with errno; not a reason not to start. kFailed: with errno. `out` gets the descriptor, at
// `at_least` or above; it is left open.
inline Taken take(const char* root, int wait_ms, int at_least, bool past_ended, int* out = nullptr) {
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
    const Taken taken = detail::attempt(path, past_ended, at_least, out);
    if (taken != Taken::kHeld || now_ms() >= until) return taken;
    timespec nap = {0, 20 * 1000 * 1000};
    nanosleep(&nap, nullptr);
  }
}

}  // namespace idroid::one_system
