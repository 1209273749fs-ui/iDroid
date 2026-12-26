// SPDX-License-Identifier: GPL-3.0-or-later

// Host test of kernel/kept_pages.h: a parent (launchd) rewrites file-backed code for itself; a
// child that restores the pages before its exec runs the file's code, and the parent its own.
//   scripts/test-host.sh
#include <sys/wait.h>

#include <cstdio>
#include <cstdlib>

#include "../../kernel/kept_pages.h"

namespace {

constexpr uint64_t kPage = 16384, kPages = 4, kSkip = kPage;  // the code starts one page into the file
char g_path[] = "/tmp/keptpages.XXXXXX";
char g_android_path[] = "/data/local/tmp/keptpages.XXXXXX";
const char* g_file;
uint64_t g_base;

void check(bool ok, const char* what) {
  if (ok) return;
  fprintf(stderr, "keptpagestest: %s\n", what);
  if (g_file) unlink(g_file);
  exit(1);
}

int run(uint64_t page) { return reinterpret_cast<int (*)()>(g_base + page * kPage)(); }

uint32_t mov_w0(uint32_t value) { return 0x52800000u | value << 5; }

void write_word(uint64_t addr, uint32_t word) {
  void* page = reinterpret_cast<void*>(addr & ~(kPage - 1));
  check(!mprotect(page, kPage, PROT_READ | PROT_WRITE), "writable page");
  memcpy(reinterpret_cast<void*>(addr), &word, 4);
  check(!mprotect(page, kPage, PROT_READ | PROT_EXEC), "executable page");
  __builtin___clear_cache(reinterpret_cast<char*>(addr), reinterpret_cast<char*>(addr + 4));
}

const char* source(uint64_t page, uint64_t* off) {
  *off = kSkip + (page - g_base);
  return g_file;
}

}  // namespace

int main() {
  int fd = mkstemp(g_path);
  g_file = g_path;
  if (fd < 0) fd = mkstemp(g_android_path), g_file = g_android_path;
  check(fd >= 0, "temporary file");
  check(!ftruncate(fd, kSkip + kPages * kPage), "file size");
  for (uint32_t i = 0; i < kPages; ++i) {
    const uint32_t code[] = {mov_w0(i + 1), 0xd65f03c0u};  // mov w0, #i+1; ret
    check(pwrite(fd, code, sizeof code, kSkip + i * kPage) == sizeof code, "file code");
  }
  void* mem = mmap(nullptr, (kPages + 1) * kPage, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  check(mem != MAP_FAILED, "address space");
  g_base = (reinterpret_cast<uint64_t>(mem) + kPage - 1) & ~(kPage - 1);
  check(mmap(reinterpret_cast<void*>(g_base), kPages * kPage, PROT_READ | PROT_EXEC, MAP_PRIVATE | MAP_FIXED, fd,
             kSkip) != MAP_FAILED, "map the code");

  static idroid::KeptPages<kPage, 2> kept;
  auto take = [](uint64_t page) {
    uint64_t off = 0;
    const char* path = source(g_base + page * kPage, &off);
    return kept.add(g_base + page * kPage, path, off);
  };
  // One whose bytes are not the file's (another patch's) is not taken: it would be lost.
  write_word(g_base + 3 * kPage, mov_w0(40));
  check(!take(3) && kept.count() == 0, "a page changed before");

  check(take(0), "take a page");
  write_word(g_base, mov_w0(10));
  check(take(0) && kept.count() == 1, "a page taken stays taken after a write");
  // Where a page cannot be made writable, vm::write_code puts anonymous memory there.
  check(take(1), "take a second page");
  void* copy = mmap(nullptr, kPage, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  check(copy != MAP_FAILED, "a copy");
  memcpy(copy, reinterpret_cast<const void*>(g_base + kPage), kPage);
  const uint32_t word = mov_w0(20);
  memcpy(copy, &word, 4);
  check(!mprotect(copy, kPage, PROT_READ | PROT_EXEC) &&
        mremap(copy, kPage, kPage, MREMAP_MAYMOVE | MREMAP_FIXED, reinterpret_cast<void*>(g_base + kPage)) != MAP_FAILED,
        "put the copy there");
  __builtin___clear_cache(reinterpret_cast<char*>(g_base + kPage), reinterpret_cast<char*>(g_base + kPage + 4));
  check(!take(2) && kept.count() == 2, "no more than there is room for");
  check(run(0) == 10 && run(1) == 20 && run(2) == 3 && run(3) == 40, "the parent runs its own code");

  const pid_t child = fork();
  if (!child) {
    const bool inherited = run(0) == 10 && run(1) == 20;
    const bool restored = kept.restore(source) && kept.count() == 0;
    _exit(inherited && restored && run(0) == 1 && run(1) == 2 && run(2) == 3 && run(3) == 40 ? 0 : 1);
  }
  int status = 1;
  check(child > 0 && waitpid(child, &status, 0) == child && status == 0, "the child runs the file's code");
  check(run(0) == 10 && run(1) == 20, "the parent keeps its own code");
  check(kept.count() == 2 && !kept.restore([](uint64_t, uint64_t*) -> const char* { return nullptr; }),
        "a page with no file is an error");
  unlink(g_file);
  puts("keptpagestest: ok");
}
