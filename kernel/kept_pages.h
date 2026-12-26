// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// Pages of file-backed code that a process rewrote for itself and that the program it execs
// next must have as the file has them. launchd is the parent of every daemon and app: the
// shared cache's mappings are kept across exec (loader::reset_and_map_shared_cache), so what
// it rewrote in them would reach all of its children.

#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>

#include <cerrno>
#include <cstdint>
#include <cstring>

namespace idroid {

template <uint64_t kPageBytes, int kMax>
class KeptPages {
 public:
  // Takes the page at `page`, which is at `off` in `path`, to be put back by restore(). Only
  // a page that still has the file's bytes: mapping the file again undoes nothing else then.
  // Called from a signal handler: no allocation. One thread at a time.
  bool add(uint64_t page, const char* path, uint64_t off) {
    for (int i = 0; i < count_; ++i)
      if (pages_[i] == page) return true;
    if (count_ >= kMax) return false;
    const int saved = errno;
    const int fd = open(path, O_RDONLY | O_CLOEXEC);
    bool same = fd >= 0;
    alignas(8) char buf[1024];
    for (uint64_t at = 0; same && at < kPageBytes; at += sizeof buf)
      same = pread(fd, buf, sizeof buf, static_cast<off_t>(off + at)) == static_cast<ssize_t>(sizeof buf) &&
             memcmp(buf, reinterpret_cast<const void*>(page + at), sizeof buf) == 0;
    if (fd >= 0) close(fd);
    errno = saved;
    if (same) pages_[count_++] = page;
    return same;
  }

  // Maps every page taken from its file again. `source(page, &off)` names the file.
  // False if one could not be: its bytes are then unknown.
  template <typename Source>
  bool restore(Source source) {
    bool ok = true;
    for (int i = 0; i < count_; ++i) {
      uint64_t off = 0;
      const char* path = source(pages_[i], &off);
      const int fd = path ? open(path, O_RDONLY | O_CLOEXEC) : -1;
      ok = fd >= 0 && mmap(reinterpret_cast<void*>(pages_[i]), kPageBytes, PROT_READ | PROT_EXEC,
                           MAP_PRIVATE | MAP_FIXED, fd, static_cast<off_t>(off)) != MAP_FAILED && ok;
      if (fd >= 0) close(fd);
    }
    clear();
    return ok;
  }

  void clear() { count_ = 0; }
  int count() const { return count_; }

 private:
  uint64_t pages_[kMax];
  int count_ = 0;
};

}  // namespace idroid
