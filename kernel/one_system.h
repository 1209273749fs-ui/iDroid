// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <errno.h>
#include <fcntl.h>
#include <sys/file.h>
#include <time.h>
#include <unistd.h>

#include <string>

namespace idroid::one_system {

// Two systems on one Data volume ruin it. The app looks for the last one's processes before it
// starts another (Kernel.awaitEnd), but only among those it may see, and only where it is what
// starts the system. This is the kernel's own answer: a lock on a file beside the root, which the
// first process takes and never lets go of. A guest process is a fork of it (and an exec of the
// guest is none of the host's), so each holds the same lock, out of the guest's reach like the
// other host descriptors, and it is free once the last of them has ended, however it ended.
enum class Taken { kYes, kHeld, kNoLock };

// Takes the lock of the system in `root`, waiting up to `wait_ms` for the one before to end.
// kHeld: it has not. kNoLock: there is no such file to be made, with errno; not a reason not to
// start. The descriptor is at `at_least` or above and is left open.
inline Taken take(const char* root, int wait_ms, int at_least, int* out = nullptr) {
  std::string path(root);
  while (path.size() > 1 && path.back() == '/') path.pop_back();
  const int low = open((path + ".in-use").c_str(), O_CREAT | O_RDWR | O_CLOEXEC | O_NOFOLLOW, 0600);
  if (low < 0) return Taken::kNoLock;
  const int fd = fcntl(low, F_DUPFD_CLOEXEC, at_least);
  const int err = errno;
  close(low);
  if (fd < 0) return errno = err, Taken::kNoLock;
  for (int waited = 0;; waited += 20) {
    if (flock(fd, LOCK_EX | LOCK_NB) == 0) break;
    if (errno == EINTR) continue;
    if (errno != EWOULDBLOCK) {
      const int why = errno;
      close(fd);
      return errno = why, Taken::kNoLock;
    }
    if (waited >= wait_ms) {
      close(fd);
      return Taken::kHeld;
    }
    timespec nap = {0, 20 * 1000 * 1000};
    nanosleep(&nap, nullptr);
  }
  if (out) *out = fd;
  return Taken::kYes;
}

}  // namespace idroid::one_system
