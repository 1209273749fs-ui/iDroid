// SPDX-License-Identifier: GPL-3.0-or-later
// Standalone Android shell client. Only use with a disposable host and synthetic pages.
#include "../gpu_test_stubs.hpp"

using namespace idroid;
int main(int argc, char** argv) {
  if (argc != 2 || strncmp(argv[1], "@tm345.", 7)) return 1;
  alarm(12);
  if (!gpu::use_host(argv[1])) return 2;
  int fd = -1;
  uint64_t size = 0;
  bool polling = false;
  if (!gpu::surface_ram(&fd, &size, &polling) || fd < 0 || size < 32768 || !polling) return 3;
  constexpr size_t length = 1920 * 1088 * 4;  // padded to whole 16 KiB pages
  if (size < length + 16384) return 12;
  iosurface::mock_page_bytes = length;
  auto* data = static_cast<uint8_t*>(mmap(nullptr, length, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 16384));
  if (data == MAP_FAILED) return 4;
  if (gpu::open(gpu::kBundleClient)) return 5;
  std::vector<uint64_t> out(5);
  std::vector<uint8_t> bytes;
  if (gpu::method(gpu::kBundleClient, 0x100, {}, "", 0, out, bytes)) return 6;
  printf("context=%llu ram=%llu\n", (unsigned long long)out[0], (unsigned long long)size);
  const uint64_t in[] = {0x4000, length, 16384, 1, 11, 1};
  memset(data, 42, length);
  int rc = gpu::method(gpu::kBundleClient, 0x109, in, "", 0, out, bytes);
  if (!rc && (out[1] != 16384 || out[4] != 1)) return 13;
  if (rc) { printf("block=%x\n", unsigned(rc)); return 7; }
  for (unsigned i = 0; i < 128; ++i) {
    gpu::surface_lock(11, false);
    memset(data, i, length);
    gpu::surface_publish(11);
    gpu::surface_lock(11, true);
    for (unsigned j = 0; j < length; ++j) if (data[j] != i) return 8;
  }
  printf("128 CPU patterns intact\n");
  const uint32_t ids[] = {11};
  if (gpu::released_surfaces(ids)) return 9;
  const uint64_t release[] = {out[0]};
  std::vector<uint64_t> none;
  if (gpu::method(gpu::kBundleClient, 8, release, "", 0, none, bytes)) return 10;
  int polls = 0;
  while (!(gpu::released_surfaces(ids) & 1)) {
    if (++polls > 100) return 11;
    usleep(10000);
  }
  printf("released after %d retries\n", polls);
  gpu::close(gpu::kBundleClient);
  munmap(data, length);
  return 0;
}
