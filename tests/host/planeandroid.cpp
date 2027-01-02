// SPDX-License-Identifier: GPL-3.0-or-later
// Android-only, off-screen. No guest, window, installed application or root needed.
// Build with NDK clang++ -std=c++17 -Ikernel -I<reims-vgpu-c/include> -static-libstdc++
// tests/host/planeandroid.cpp -landroid -lEGL -lGLESv3.
#include <android/hardware_buffer.h>
#include <cassert>
#include <algorithm>
#include <chrono>
#include <poll.h>
#include <cstdio>
#include <cstring>
#include <vector>
#include <unistd.h>
#include "reims_vgpu.h"

#include "../../gpu/host/swap_images.hpp"
struct DisplayOut {
  struct Pending {
    RvgAndroidAhbReleaseFn release;
    void* key;
  };
  std::vector<Pending> pending;
  std::vector<uint32_t> pixels;
  bool defer = false, visible = true, bench = false;
  unsigned count = 0;
  bool showing() const { return visible; }
  DisplayColorState applied;
  void note_presented(uint32_t, uint64_t, const DisplayColorState& color) { applied = color; }
  void note_drawn(uint32_t) {}
  RvgAndroidAhbSink ahb_sink() {
    RvgAndroidAhbSink s{};
    s.ctx = this;
    s.max_images = 5;
    s.usage = AHARDWAREBUFFER_USAGE_GPU_FRAMEBUFFER | AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE |
              (bench ? AHARDWAREBUFFER_USAGE_COMPOSER_OVERLAY : AHARDWAREBUFFER_USAGE_CPU_READ_OFTEN);
    s.present = [](void* ctx, const void*, void* raw, int32_t fence, int64_t,
                   RvgAndroidAhbReleaseFn release, void* key) {
      auto& out = *static_cast<DisplayOut*>(ctx);
      if (out.bench) {
        if (fence >= 0) {
          pollfd p{fence, POLLIN, 0};
          int ready = poll(&p, 1, 3000);
          close(fence);
          assert(ready == 1 && p.revents == POLLIN);
        }
        release(key, -1, false);
        return;
      }
      auto* b = static_cast<AHardwareBuffer*>(raw);
      AHardwareBuffer_Desc desc{};
      AHardwareBuffer_describe(b, &desc);
      void* addr = nullptr;
      int rc = AHardwareBuffer_lock(b, AHARDWAREBUFFER_USAGE_CPU_READ_OFTEN, fence, nullptr, &addr);
      if (fence >= 0) close(fence);
      assert(rc == 0 && addr);
      out.pixels.resize(desc.width * desc.height);
      for (unsigned y = 0; y < desc.height; ++y)
        memcpy(out.pixels.data() + y * desc.width, static_cast<uint32_t*>(addr) + y * desc.stride, desc.width * 4);
      rc = AHardwareBuffer_unlock(b, nullptr);
      assert(rc == 0);
      ++out.count;
      if (out.defer) out.pending.push_back({release, key});
      else release(key, -1, false);
    };
    return s;
  }
};
#include <EGL/egl.h>
static unsigned failures;
static EGLBoolean make_current(EGLDisplay d, EGLSurface draw, EGLSurface read, EGLContext context) {
  if (context && failures) {
    --failures;
    return EGL_FALSE;
  }
  return eglMakeCurrent(d, draw, read, context);
}
#define eglMakeCurrent make_current
#include "../../gpu/host/plane_renderer.hpp"
#undef eglMakeCurrent

int main(int argc, char** argv) {
  using namespace idroid::planes;
  PlaneRenderer renderer;
  DisplayOut out;
  Frame f{};
  if (argc == 2 && (!strcmp(argv[1], "grade") || !strcmp(argv[1], "gradecheck"))) {
    // 1:1 rotated BGRA, padded rows, non-identity display matrix.
    out.bench = true;
    f.width = 2007;
    f.height = 2853;
    f.count = f.changed = 1;
    f.layers[0] = {{0,2853,2007,2864*4},{},{0,0,2853,2007},{0,0,2007,2853},0,1,0x42475241,0,1};
    std::vector<uint32_t> data(2864 * 2007);
    for (unsigned i = 0; i < data.size(); ++i) data[i] = 0xff000000 | (i * 2654435761u >> 8);
    DisplayColorState tint;
    tint.applied = true;
    tint.matrix[4] = .85f;
    tint.matrix[8] = .6f;
    if (!strcmp(argv[1], "gradecheck")) {
      out.bench = false;
      for (unsigned turn : {1u, 3u}) {
        f.layers[0].turn = turn;
        for (unsigned format : {0x42475241u, 0x52474241u, 32u}) {
          f.layers[0].format = format;
          ++f.serial;
          assert(renderer.render(f, data.data(), data.size()*4, out, nullptr, tint));
          assert(out.pixels.size() == f.width*f.height);
          // Compare synthetic pixel buffers across renderer builds
          // via a digest, without saving screen contents.
          uint64_t hash = 14695981039346656037ull;
          for (auto pixel : out.pixels) hash = (hash ^ pixel) * 1099511628211ull;
          printf("turn %u format %x pixels %016llx\n", turn, format, (unsigned long long)hash);
        }
      }
      return 0;
    }
    std::vector<double> samples;
    for (int i = 0; i < 48; ++i) {
      f.previous = f.serial++;
      const auto t = std::chrono::steady_clock::now();
      if (!renderer.render(f, data.data(), data.size()*4, out, nullptr, tint)) return 2;
      const auto dt = std::chrono::steady_clock::now() - t;
      if (i >= 8) samples.push_back(std::chrono::duration<double,std::milli>(dt).count());
    }
    std::sort(samples.begin(), samples.end());
    printf("grade 40 samples: p50 %.2f ms, p95 %.2f ms\n", samples[19], samples[37]);
    return 0;
  }
  if (argc == 2 && !strcmp(argv[1], "bench")) {
    // Serial wall time through a signalled output fence, excluding guest rendering,
    // Vulkan readback, the display socket and the system compositor.
    out.bench = true;
    f.width = 2007;
    f.height = 2853;
    f.count = 2;
    constexpr unsigned top = 1920 * 1080;
    std::vector<uint32_t> data(top + 2048 * 2853, 0x80404040);
    std::fill_n(data.begin(), top, 0xff404040);
    f.layers[0] = {{0,1920,1080,7680},{},{0,0,1920,1080},{0,0,2007,2853},0,1,0x42475241,0,1};
    f.layers[1] = {{top*4,2007,2853,8192},{},{0,0,2007,2853},{0,0,2007,2853},1,0,0x42475241,0,2};
    for (unsigned changes : {3,1,3,1}) {
      std::vector<double> samples;
      for (int i = 0; i < 48; ++i) {
        f.changed = i == 0 ? 3 : changes;
        f.previous = f.serial++;
        auto t = std::chrono::steady_clock::now();
        bool ok = renderer.render(f, data.data(), data.size() * 4, out);
        if (!ok) return 2;
        auto dt = std::chrono::steady_clock::now() - t;
        if (i >= 8) samples.push_back(std::chrono::duration<double,std::milli>(dt).count());
      }
      std::sort(samples.begin(), samples.end());
      printf("change %u, 40 samples: p50 %.2f ms, p95 %.2f ms\n", changes, samples[19], samples[37]);
    }
    return 0;
  }
  f.width = f.height = 4;
  f.count = 1;
  f.changed = 1;
  constexpr unsigned red = 0xff0000ff, green = 0xff00ff00, blue = 0xffff0000, white = 0xffffffff;
  uint32_t ram[64] = {red,green,blue,white,0x80000080,green,blue,white};
  f.layers[0] = {{0,2,2,8},{},{0,0,2,2},{0,0,4,4},0,0,0x52474241,0,1};
  bool busy = false;
  auto render = [&]() {
    f.previous = f.serial++;
    return renderer.render(f, ram, sizeof ram, out, &busy);
  };
  const unsigned corners[4][4] = {{red,green,blue,white},{green,white,red,blue},
                                   {white,blue,green,red},{blue,red,white,green}};
  for (unsigned turn = 0; turn < 4; ++turn) {
    f.layers[0].turn = turn;
    assert(render());
    for (unsigned i = 0; i < 4; ++i) assert(out.pixels[(i/2)*12+(i%2)*3] == corners[turn][i]);
  }
  // Swap red and blue over opaque black, including a premultiplied pixel.
  DisplayColorState swap_rb;
  swap_rb.applied = true;
  swap_rb.matrix[0] = swap_rb.matrix[8] = 0;
  swap_rb.matrix[2] = swap_rb.matrix[6] = 1;
  // Cropped 3x2 in padded rows. Verify all 16 output pixels including the
  // black border, premultiplied red, and swapped destination axes.
  {
    auto original = f.layers[0];
    uint32_t src[18] = {};
    const uint32_t input[] = {red, green, blue, white, 0x80000080, 0};
    const uint32_t expected[] = {blue, green, red, white, 0xff800000, 0xff000000};
    for (unsigned i = 0; i < 6; ++i) src[7 + i%3 + i/3*6] = input[i];
    for (unsigned turn = 0; turn < 4; ++turn) {
      f.layers[0] = {{0,5,3,24},{},{1,1,3,2},{1,1,turn&1 ? 2u : 3u,turn&1 ? 3u : 2u},
                     0,turn,0x52474241,0,1};
      ++f.serial;
      assert(renderer.render(f, src, sizeof src, out, &busy, swap_rb) && !busy);
      std::vector<uint32_t> want(16, 0xff000000);
      for (unsigned i = 0; i < 6; ++i) {
        unsigned x = i%3, y = i/3;
        unsigned dx[] = {x, y, 2-x, 1-y}, dy[] = {y, 2-x, 1-y, x};
        want[5 + dx[turn] + 4*dy[turn]] = expected[i];
      }
      assert(out.pixels == want);
    }
    f.layers[0] = original;
  }
  f.layers[0].turn = 0;
  f.layers[0].dst[2] = f.layers[0].dst[3] = 2;
  ram[0] = 0x80000080;
  ++f.serial;
  assert(renderer.render(f, ram, sizeof ram, out, &busy, swap_rb) && !busy);
  assert(out.pixels[0] == 0xff800000 && out.pixels[1] == green &&
         out.pixels[4] == red && out.pixels[15] == 0xff000000);
  for (unsigned format : {0x42475241u, 32u}) {
    f.layers[0].format = format;
    ram[0] = format == 32 ? 0x00008080 : 0x80800000;
    ++f.serial;
    assert(renderer.render(f, ram, sizeof ram, out, &busy, swap_rb) && !busy);
    assert(out.pixels[0] == 0xff800000 && out.pixels[15] == 0xff000000);
  }
  ram[0] = red;
  f.layers[0].dst[2] = f.layers[0].dst[3] = 4;
  f.layers[0].format = 0x42475241;
  assert(render());
  ram[3] = red;  // the first full frame has already been recycled
  f.layers[1] = {{16,1,1,4},{},{0,0,1,1},{0,0,2,2},1,0,0x52474241,0,2};
  f.count = 2;
  f.changed = 2;  // overlay-only delta must retain the old primary
  assert(render() && out.pixels[15] == white);
  ram[3] = white;
  f.changed = 3;
  assert(render());
  assert(out.pixels[0] == 0xff7f0080 && out.pixels[15] == white);
  // Bottom update fell back to CPU. On the overlay-only RPC the producer
  // address contains old pixels, the private staging copy contains blue.
  struct Saved {
    unsigned slot;
    uint64_t version;
    Layer wire;
    bool mapped, snapshot;
  };
  Frame replay = f;
  replay.count = 0;
  replay.changed = 2;
  replay.serial++;
  ram[8] = ram[9] = ram[10] = ram[11] = red; // BGRA bytes
  assert(append(replay, Saved{0, 101, f.layers[0], false, true}, [](Layer& l) {
    l.y.at = 32;
    l.surface = 10;
    return true;
  }));
  assert(append(replay, Saved{1, 102, f.layers[1], true, false}, [](Layer&) { return false; }));
  assert(replay.changed == 3 && renderer.render(replay, ram, sizeof ram, out, &busy));
  assert(!busy && out.pixels[15] == blue);
  f.serial = replay.serial;
  f.versions[1] = 102;
  ram[4] = white;  // recycled producer, not the stored overlay
  f.changed = 1;
  assert(render() && out.pixels[0] == 0xff7f0080);
  // The caller never resends the overlay. Its producer memory is already white.
  failures = 1;
  for (int i = 0; i < 300; ++i)
    assert(render() && !busy && out.pixels[0] == 0xff7f0080);
  failures = 2;
  assert(!render() && renderer.resets() == 1 && renderer.retry_notice() == 1);
  assert(renderer.retry_ms() > 0 && renderer.retry_ms() <= 1000);
  sleep(1);
  assert(render() && !busy && out.pixels[0] == 0xff7f0080);
  failures = 3;  // Two failed binds and failure to bind the replacement context.
  assert(!render() && !failures && renderer.retry_notice() == 1);
  sleep(1);
  assert(render() && !busy && out.pixels[0] == 0xff7f0080);
  // A fresh host cannot reconstruct a missing overlay. Suppress delivery and alert.
  PlaneRenderer fresh;
  DeliveryWatch watch;
  unsigned alerts = 0;
  for (unsigned i = 0; i < 1300; ++i) {
    ++f.serial;
    assert(fresh.render(f, ram, sizeof ram, out, &busy) && busy && fresh.active(0) == 1);
    alerts += watch.stalled(true, !busy, 1 + uint64_t(i) * 10000000);
  }
  assert(alerts == 3);
  f.changed = 3;
  ram[4] = 0x80000080;
  assert(render() && !busy);
  f.versions[1] = 0;
  f.layers[3] = f.layers[1];
  f.layers[1] = {{20,1,1,4},{},{0,0,1,1},{0,0,4,4},2,0,0x52474241,0,3};
  f.layers[2] = {{24,1,1,4},{},{0,0,1,1},{0,0,2,4},3,0,0x52474241,0,4};
  f.count = 4;
  f.changed = 13;
  assert(render() && out.pixels[0] == 0xff7f0080 && out.pixels[12] == blue && out.pixels[15] == green);
  f.count = 1;
  f.layers[0] = {{0,2,2,8},{},{1,0,1,1},{1,1,2,2},0,0,0x52474241,0,1};
  assert(render() && out.pixels[0] == 0xff000000 && out.pixels[5] == green);
  f.layers[0] = {{0,2,2,4},{8,1,1,4},{0,0,2,2},{0,0,4,4},0,0,0x78343230,1,1};
  ram[0] = ram[1] = 0xeb00eb00;
  ram[2] = 0x80008000;
  assert(render() && out.pixels[0] == white);
  ram[0] = ram[1] = 0xeb001000;
  assert(render() && (out.pixels[1] & 255) >= 62 && (out.pixels[1] & 255) <= 65);
  f.layers[0] = {{0,2,2,2},{4,1,1,2},{0,0,2,2},{0,0,4,4},0,0,0x34323076,1,1};
  ram[0] = 0x10101010;
  ram[1] = 0x8080;
  assert(render() && out.pixels[0] == 0xff000000);
  f.display = 1;
  f.changed = 0;
  assert(!render());
  f.changed = 1;
  f.width = 8;
  out.defer = true;
  for (int i = 0; i < 5; ++i) assert(render());
  ram[0] = 0xebebebeb;  // NV12 luma, keep neutral chroma in ram[1]
  assert(render() && busy && out.pending.size() == 5);
  f.changed = 0;
  ram[0] = ram[1] = 0x10101010;
  for (auto& p : out.pending) p.release(p.key, -1, true);
  out.defer = false;
  assert(render() && !busy && out.pixels[0] == white);
  out.visible = false;
  assert(!render() && !busy);
  ram[1] = 0x8080;
  f.cache_only = 1;
  f.changed = 1;
  f.versions[0] = 123;
  assert(render() && busy);
  out.visible = true;
  f.cache_only = 0;
  f.changed = 0;
  f.previous = 0;
  f.serial += 5; // Lost reply. A matching private slot survives.
  assert(render() && !busy && out.pixels[0] == 0xff000000);
  f.versions[0] = 124; // Update failed before upload.
  assert(render() && busy && renderer.active(1) == 0);
  ram[0] = 0xebebebeb;
  ram[1] = 0x8080;
  f.changed = 1;
  DisplayColorState color;
  color.applied = true;
  color.matrix[4] = color.matrix[8] = 0;
  ++f.serial;
  assert(renderer.render(f, ram, sizeof ram, out, &busy, color) && !busy);
  assert(out.applied.same_as(color) && out.pixels[0] == red);
  assert(render() && out.pixels[0] == white && !out.applied.applied);
  failures = 2;
  assert(!render() && !failures && renderer.retry_notice() == 1);
  assert(!render() && !renderer.retry_notice());
  sleep(1);
  assert(render() && !busy && out.pixels[0] == white);
  printf("Android planes: %u offscreen frames OK\n", out.count);
}
