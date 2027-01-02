// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "../../kernel/gpu.h"
#include "../../kernel/gpu_link.h"
#include "../../kernel/gpu_shm_rpc.h"
#include "../../kernel/shm.h"
#include "../../kernel/vm.h"

namespace idroid {
bool thread_ending() { return false; }
char g_exe_path[1024] = "gpulocktest";
uint32_t g_log_mask = 0;
std::atomic<int> gone_lines{0};
void logf(const char* fmt, ...) {
  if (strstr(fmt, "the GPU's host at")) ++gone_lines;
  va_list ap;
  va_start(ap, fmt);
  vfprintf(stderr, fmt, ap);
  va_end(ap);
  fputc(10, stderr);
}
[[noreturn]] void fatal(const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vfprintf(stderr, fmt, ap);
  va_end(ap);
  fputc(10, stderr);
  abort();
}
namespace path {
const char* root() { return ""; }
const char* shm_dir() { return "/tmp"; }
}  // namespace path
namespace vm {
uint64_t allocate(uint64_t len, uint64_t, uint64_t, bool) {
  void* p = mmap(nullptr, len, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  return p == MAP_FAILED ? 0 : reinterpret_cast<uint64_t>(p);
}
void release(uint64_t addr, uint64_t len) { munmap(reinterpret_cast<void*>(addr), len); }
}  // namespace vm
namespace iosurface {
int32_t event_token(uint32_t id, bool exporting, std::span<const uint64_t> in, std::span<uint64_t> out) {
  if (id != 7 || in.size() != 3 || in[2] != 9 || out.size() != (exporting ? 1u : 2u)) return -1;
  out[0] = 0;
  if (!exporting) out[1] = 42;
  return 0;
}
std::atomic<uint64_t> unconfirmed{0};
bool retain_texture_token(uint32_t, bool) { return false; }
void release_texture_token(uint32_t) {}
std::atomic<bool> mock_may_defer{false};
uint64_t mock_page_bytes = 16384;
bool separate_controls = false;
bool texture_source = false;
bool pages_for_gpu(uint32_t id, uint64_t, uint64_t, uint64_t* at, uint64_t* bytes, bool* may_defer) {
  *at = 16384;
  *bytes = mock_page_bytes;
  if (may_defer) *may_defer = mock_may_defer.load(std::memory_order_acquire);
  if (texture_source && id == 15) {
    *at += mock_page_bytes + 3 * 16384;
    return true;
  }
  if (separate_controls && id >= 12 && id <= 14) {
    *at += mock_page_bytes + (id - 12) * 16384;
    *bytes = 16384;
    return true;
  }
  return id == 11 || id == 12;
}
void registration_done(uint32_t id, uint64_t client) {
  if (id == 11) unconfirmed = client;
}
}  // namespace iosurface
namespace shm {
void* alloc(size_t n) {
  // As in the kernel arena, processes see the same GPU host state after fork.
  void* p = mmap(nullptr, n, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
  if (p == MAP_FAILED) abort();
  return p;
}
void* alloc_raw(size_t n) { return calloc(1, n); }
void free(void*) {}
void zero(void*, size_t) {}
void Lock::lock() {
  while (s_.exchange(1, std::memory_order_acquire) != 0) {
  }
}
void Lock::unlock() { s_.store(0, std::memory_order_release); }
void wake_all(std::atomic<uint32_t>* word) { word->fetch_add(1, std::memory_order_release); }
void futex_wake_one(std::atomic<uint32_t>*) {}
void futex_wake_all(std::atomic<uint32_t>*) {}
bool wait(std::atomic<uint32_t>*, uint32_t, int64_t, bool*) { return true; }
void quiesce_others() {}
void reset_after_fork() {}
QuiesceGuard::QuiesceGuard() {}
QuiesceGuard::~QuiesceGuard() {}
}  // namespace shm
}  // namespace idroid
