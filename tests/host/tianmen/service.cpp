// SPDX-License-Identifier: GPL-3.0-or-later
// Standalone Android shell client. Only use with a disposable host and synthetic pages.
#include "../gpu_test_stubs.hpp"
#include <sys/stat.h>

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
  const size_t mapped = length + 3 * 16384;
  if (size < mapped + 16384) return 12;
  iosurface::mock_page_bytes = length;
  auto* data = static_cast<uint8_t*>(mmap(nullptr, mapped, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 16384));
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
  const bool relay = getenv("TM_RELAY") != nullptr;
  uint64_t offsets[] = {out[0], 0, 0, 0};
  if (relay) {
    iosurface::separate_controls = true;
    constexpr unsigned W = 1920, H = 1080, N = W * H;
    gpu::surface_lock(11, false);
    idroid::planes::Frame f{};
    f.width = W; f.height = H; f.count = 4;
    auto* ram = reinterpret_cast<uint32_t*>(data);
    constexpr unsigned control = length / 4;
    for (unsigned j = 1; j < 4; ++j) {
        unsigned word = control + (j-1) * 4096;
        unsigned at = 16384 + word * 4;
        const uint64_t block[] = {at, 16384, 16384, 1, 11+j, 1};
        ram[word] = j == 3 ? 0x80800000 : 0xff000000 | (255u << (8*(j-1)));
        if (gpu::method(gpu::kBundleClient, 0x109, block, "", 0, out, bytes)) return 16;
        offsets[j] = out[0];
        f.layers[j] = {{at,1,1,4},{},{0,0,1,1},{8*(j-1),0,8,8},j,0,0x52474241,0,11+j};
        gpu::surface_publish(11+j);
        f.versions[j] = 1;
    }
    for (unsigned i = 0; i < 32; ++i) {
        gpu::surface_lock(11, false);
        // Encode the same expected output into all four input orientations.
        unsigned turn = i % 4, w = turn & 1 ? H : W, h = N/w;
        f.layers[0] = {{16384,w,h,w*4},{},{0,0,w,h},{0,0,W,H},0,turn,0x52474241,0,11};
        for (unsigned y = 0; y < H; ++y) {
            for (unsigned x = 0; x < W; ++x) {
                unsigned offsets[] = {y*W+x, x*H+H-1-y, (N-1)-y*W-x, (W-1-x)*H+y};
                ram[offsets[turn]] = 0xff000000 | (i<<16) | ((y&255)<<8) | (x&255);
            }
        }
        f.previous = f.serial++;
        f.versions[0] = i + 1;
        f.changed = i ? 1 : 15;
        if (i >= 16) {
            f.layers[0] = {{16384,H,W,H*4},{},{0,0,H,W},{0,0,W,H},0,3,0x52474241,0,11};
            f.versions[0] = 16;
            f.changed = 2;
            f.versions[1] = i+1;
            std::fill_n(ram, N, 0xff000000);
            gpu::surface_lock(12, false);
            ram[control] = 0xff000000 | (128+i);
        }
        f.swap = i + 1;
        gpu::surface_publish(i < 16 ? 11 : 12);
        bool hidden = false, skip = false;
        unsigned cooling = 0;
        if (!gpu::compose(f, &hidden, &skip, &cooling) || hidden || skip) {
            fprintf(stderr, "compose failed frame=%u hidden=%d skip=%d cooling=%u\n", i, hidden, skip, cooling);
            return 14;
        }
        for (int j = 0; ; ++j) {
            struct stat st{};
            if (!stat("ack", &st) && st.st_size == i+1) break;
            if (j >= 2000) return 15;
            usleep(1000);
        }
    }
  }
  const uint32_t ids[] = {11, 12, 13, 14};
  unsigned count = relay ? 4 : 1;
  std::span<const uint32_t> held(ids, count);
  if (gpu::released_surfaces(held)) return 9;
  std::vector<uint64_t> none;
  for (unsigned j = 0; j < count; ++j) {
    const uint64_t release[] = {offsets[j]};
    if (gpu::method(gpu::kBundleClient, 8, release, "", 0, none, bytes)) return 10;
  }
  int polls = 0;
  while (gpu::released_surfaces(held) != (1u << count) - 1) {
    if (++polls > 100) return 11;
    usleep(10000);
  }
  printf("%u released after %d retries\n", count, polls);
  gpu::close(gpu::kBundleClient);
  munmap(data, mapped);
  return 0;
}
