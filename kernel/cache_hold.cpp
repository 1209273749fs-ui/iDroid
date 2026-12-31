// SPDX-License-Identifier: GPL-3.0-or-later

// The program behind `ikernel --hold-cache` (cache_hold.h). It touches no guest state.
#include "cache_hold.h"

#include <dirent.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#ifndef MADV_POPULATE_READ
#define MADV_POPULATE_READ 22
#endif

namespace idroid::cache_hold {
namespace {

constexpr size_t kPage = 4096, kBlock = kPage * kBlockPages;

struct File {
  std::string name;
  char* map;
  size_t pages;
  int64_t mtime;
};

uint64_t meminfo(const char* format) {
  FILE* f = fopen("/proc/meminfo", "re");
  if (!f) return 0;
  char line[128];
  unsigned long long kb = 0;
  while (fgets(line, sizeof line, f))
    if (sscanf(line, format, &kb) == 1) break;
  fclose(f);
  return kb << 10;
}
uint64_t available() { return meminfo("MemAvailable: %llu"); }

void say(const char* what, size_t held, size_t blocks, uint64_t available) {
  char when[16];
  const time_t now = time(nullptr);
  tm t{};
  localtime_r(&now, &t);
  strftime(when, sizeof when, "%H:%M:%S", &t);
  printf("[%s] hold-cache %s: held=%zuMiB of=%zuMiB available=%lluMiB host-locked=%lluMiB\n", when, what,
         held >> 20, blocks * kBlock >> 20, static_cast<unsigned long long>(available >> 20),
         // Less than what is held: large folios of which only a part is locked stay on the host's lists.
         static_cast<unsigned long long>(meminfo("Mlocked: %llu") >> 20));
  fflush(stdout);
}

std::vector<File> map_files(const char* dir) {
  std::vector<File> files;
  DIR* d = opendir(dir);
  if (!d) return files;
  while (const dirent* e = readdir(d)) {
    const std::string name = e->d_name;
    // The cache and its parts; its symbols are for debuggers.
    if (!name.starts_with("dyld_shared_cache_arm64e") || name.ends_with(".symbols") ||
        name.ends_with(".map") || name.ends_with(".atlas"))
      continue;
    const int fd = openat(dirfd(d), e->d_name, O_RDONLY | O_CLOEXEC);
    if (fd < 0) continue;
    struct stat st;
    if (fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && st.st_size >= static_cast<off_t>(kPage)) {
      const size_t pages = static_cast<size_t>(st.st_size) / kPage;
      void* p = mmap(nullptr, pages * kPage, PROT_READ, MAP_SHARED, fd, 0);
      if (p != MAP_FAILED) files.push_back({name, static_cast<char*>(p), pages, st.st_mtime});
    }
    close(fd);
  }
  closedir(d);
  std::sort(files.begin(), files.end(), [](const File& a, const File& b) { return a.name < b.name; });
  return files;
}

// Adds each block of `f` that is in memory with how often its pages are mapped. False: not told here.
bool look(const File& f, uint32_t file, int pagemap, int counts, std::vector<Block>& out) {
  std::vector<unsigned char> in(f.pages);
  if (mincore(f.map, f.pages * kPage, in.data()) != 0) return false;
  // A page has to be in this process's tables for its frame's number. Only pages in memory are asked
  // for: this must not read the cache in.
  for (size_t i = 0; i < f.pages;) {
    if (!(in[i] & 1)) { ++i; continue; }
    size_t n = i;
    while (n < f.pages && (in[n] & 1)) ++n;
    madvise(f.map + i * kPage, (n - i) * kPage, MADV_POPULATE_READ);
    i = n;
  }
  std::vector<uint64_t> frames(f.pages), mapped(f.pages);
  const off_t at = static_cast<off_t>(reinterpret_cast<uintptr_t>(f.map) / kPage * 8);
  if (pread(pagemap, frames.data(), f.pages * 8, at) != static_cast<ssize_t>(f.pages * 8)) return false;
  bool any = false, told = false;
  const auto frame = [&](size_t i) { return frames[i] >> 63 ? frames[i] & ((1ull << 55) - 1) : 0; };
  for (size_t i = 0; i < f.pages;) {
    const uint64_t pfn = frame(i);
    size_t n = i + 1;
    if (pfn) {
      while (n < f.pages && frame(n) == pfn + (n - i)) ++n;
      any = true;
      if (pread(counts, &mapped[i], (n - i) * 8, static_cast<off_t>(pfn * 8)) > 0) told = true;
    } else if (frames[i] >> 63) {
      any = true;
    }
    i = n;
  }
  if (any && !told) return false;
  for (size_t b = 0; b * kBlockPages < f.pages; ++b) {
    uint64_t share = 0;
    for (size_t i = b * kBlockPages; i < std::min(f.pages, (b + 1) * kBlockPages); ++i)
      share += std::min<uint64_t>(mapped[i], 4096);
    if (share) out.push_back({file, static_cast<uint32_t>(b), static_cast<uint32_t>(share)});
  }
  return true;
}

struct Holder {
  std::vector<File> files;
  std::vector<std::vector<bool>> held;  // by file and block
  size_t bytes = 0;

  size_t length(uint32_t file, size_t first, size_t n) const {
    return std::min(files[file].pages * kPage, (first + n) * kBlock) - first * kBlock;
  }

  // Takes what is not held out of this process's tables, where a look put it: that is no use of a page.
  void forget() {
    for (uint32_t f = 0; f < files.size(); ++f)
      for (size_t b = 0; b * kBlockPages < files[f].pages;) {
        size_t n = b;
        while (n * kBlockPages < files[f].pages && !held[f][n]) ++n;
        if (n > b) madvise(files[f].map + b * kBlock, length(f, b, n - b), MADV_DONTNEED);
        b = n + 1;
      }
  }

  // Makes what is held `want`, which is in order, for as long as there is room: a page that is not in
  // memory is read in here.
  void set(const std::vector<Block>& want) {
    std::vector<std::vector<bool>> next(files.size());
    for (size_t f = 0; f < files.size(); ++f) next[f].resize(files[f].pages / kBlockPages + 1);
    for (const Block& b : want) next[b.file][b.index] = true;
    constexpr size_t kLook = 16 << 20;
    size_t looked = bytes;
    for (const bool lock : {false, true}) {  // lets go first
      for (uint32_t f = 0; f < files.size(); ++f) {
        const auto differs = [&](size_t b) { return next[f][b] == lock && held[f][b] != lock; };
        for (size_t b = 0; b < next[f].size();) {
          if (!differs(b)) { ++b; continue; }
          size_t n = b;
          while (n < next[f].size() && differs(n) && (n - b) * kBlock < kLook) ++n;
          if (lock && bytes >= looked + kLook) {
            looked = bytes;
            if (!hold_now(true, available(), bytes)) return;
          }
          const size_t len = length(f, b, n - b);
          char* at = files[f].map + b * kBlock;
          if (lock) {
            if (mlock(at, len) == 0) {
              bytes += len;
              for (size_t i = b; i < n; ++i) held[f][i] = true;
            } else {
              munlock(at, len);  // it may have locked a part
            }
          } else {
            munlock(at, len);
            madvise(at, len, MADV_DONTNEED);
            bytes -= len;
            for (size_t i = b; i < n; ++i) held[f][i] = false;
          }
          b = n;
        }
      }
    }
  }
};

uint64_t signature(const std::vector<File>& files) {
  uint64_t h = 1469598103934665603ull;
  const auto mix = [&h](uint64_t v) {
    for (int i = 0; i < 8; ++i) h = (h ^ (v >> i * 8 & 0xff)) * 1099511628211ull;
  };
  for (const File& f : files) {
    for (const char c : f.name) mix(static_cast<unsigned char>(c));
    mix(f.pages);
    mix(static_cast<uint64_t>(f.mtime));
  }
  return h;
}

// What the last run picked, so that this one holds it before iOS starts to compete for memory.
std::vector<Block> load(const char* path, const Holder& h, size_t cap) {
  std::vector<Block> list;
  FILE* f = fopen(path, "re");
  if (!f) return list;
  unsigned long long sig = 0;
  if (fscanf(f, "%llx", &sig) == 1 && sig == signature(h.files)) {
    Block b;
    while (list.size() < cap && fscanf(f, "%u %u %u", &b.file, &b.index, &b.share) == 3)
      if (b.file < h.files.size() && b.index * kBlockPages < h.files[b.file].pages) list.push_back(b);
  }
  fclose(f);
  return pick(std::move(list), cap);
}

void save(const char* path, const Holder& h, const std::vector<Block>& list) {
  const std::string next = std::string(path) + ".new";
  FILE* f = fopen(next.c_str(), "we");
  if (!f) return;
  fprintf(f, "%llx\n", static_cast<unsigned long long>(signature(h.files)));
  for (const Block& b : list) fprintf(f, "%u %u %u\n", b.file, b.index, b.share);
  const bool ok = !ferror(f);
  if (fclose(f) == 0 && ok) rename(next.c_str(), path);
  else unlink(next.c_str());
}

}  // namespace

int run(int argc, char** argv) {
  if (argc != 4) {
    fprintf(stderr, "usage: ikernel --hold-cache DIR MIB LIST PID\n");
    return 2;
  }
  const size_t cap = static_cast<size_t>(std::clamp(atoi(argv[1]), 0, 1024)) * (1 << 20) / kBlock;
  const char* list_path = argv[2];
  const pid_t with = atoi(argv[3]);
  // Where the host has to end a process after all, this one costs nobody anything.
  if (FILE* f = fopen("/proc/self/oom_score_adj", "we")) {
    fputs("1000", f);
    fclose(f);
  }
  setpriority(PRIO_PROCESS, 0, 10);
  const rlimit all{RLIM_INFINITY, RLIM_INFINITY};
  setrlimit(RLIMIT_MEMLOCK, &all);

  Holder h;
  h.files = map_files(argv[0]);
  if (h.files.empty() || !cap) {
    fprintf(stderr, "hold-cache: no cache in %s: %s\n", argv[0], strerror(errno));
    return 1;
  }
  h.held.resize(h.files.size());
  for (size_t f = 0; f < h.files.size(); ++f) h.held[f].resize(h.files[f].pages / kBlockPages + 1);
  const int pagemap = open("/proc/self/pagemap", O_RDONLY | O_CLOEXEC);
  const int counts = open("/proc/kpagecount", O_RDONLY | O_CLOEXEC);

  std::vector<Block> want = load(list_path, h, cap);
  bool holding = false;
  // iOS's own start, the apps opened next, and then what has come into use since.
  int kLooks[] = {20, 60, 180, 600};
  if (const char* first = getenv("IDROID_HOLD_FIRST_LOOK")) kLooks[0] = atoi(first);  // for a test
  size_t looks = 0;
  for (int second = 0;; ++second) {
    if (with > 0 && kill(with, 0) != 0 && errno == ESRCH) break;
    const uint64_t left = available();
    // Nothing to hold yet is not holding: the first list has to find room as any other.
    const bool hold = !want.empty() && hold_now(holding, left, h.bytes);
    if (hold != holding) {
      h.set(hold ? want : std::vector<Block>{});
      holding = hold;
      say(hold ? "holds" : "lets go", h.bytes, want.size(), available());
    }
    if (looks < std::size(kLooks) && second >= kLooks[looks]) {
      ++looks;
      std::vector<Block> all;
      bool told = pagemap >= 0 && counts >= 0;
      for (uint32_t f = 0; told && f < h.files.size(); ++f) {
        told = look(h.files[f], f, pagemap, counts, all);
      }
      h.forget();
      if (!told) {
        say("cannot tell which pages are shared", h.bytes, want.size(), left);
        looks = std::size(kLooks);
      } else {
        const size_t seen = all.size();
        want = pick(std::move(all), cap);
        if (holding) h.set(want);
        save(list_path, h, want);
        printf("hold-cache: %zu of %zu blocks in memory picked, the least shared by %u\n", want.size(),
               seen, want.empty() ? 0 : std::min_element(want.begin(), want.end(), [](auto& a, auto& b) {
                                           return a.share < b.share;
                                         })->share / static_cast<uint32_t>(kBlockPages));
        say("looked", h.bytes, want.size(), available());
      }
    }
    sleep(1);
  }
  return 0;
}

}  // namespace idroid::cache_hold
