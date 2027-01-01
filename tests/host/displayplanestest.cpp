// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../kernel/display_planes.h"
#include <cassert>
#include <memory>
#include <vector>
#include <cstdio>

int main() {
  using namespace idroid::planes;
  for (unsigned old = 0; old < 16; ++old)
    for (unsigned change = 0; change < 16; ++change)
      for (unsigned clear = 0; clear < 16; ++clear)
        for (unsigned shown = 0; shown < 16; ++shown) {
          unsigned out = active(old, change, clear, shown);
          for (unsigned bit = 1; bit < 16; bit *= 2) {
            bool expected = !(clear & bit) && ((change & bit ? shown : old) & bit);
            assert(bool(out & bit) == expected);
          }
        }
  assert(active(3, 1, 0, 1) == 3);
  assert(active(7, 7, 4, 7) == 3);
  assert(order[0] == 0 && order[1] == 2 && order[3] == 1);
  // Producer timeout: overlay alone cannot complete the new picture.
  assert(!retained(3, 0, 41, 42));
  // Lost reply after upload: slot 0 remains usable despite a stale frame serial.
  assert(retained(3, 0, 42, 42));
  // Fold: a cache-only update belongs to its own panel. A new host starts empty.
  assert(!retained(0, 0, 42, 42));
  assert(!retained(2, 0, 42, 42));
  assert(retained(2, 1, 43, 43));
  assert(!retained(3, 1, 0, 0));
  struct LayerState {
    unsigned slot;
    uint64_t version;
    std::shared_ptr<int> held;
  };
  std::vector<LayerState> history, updates;
  auto apply = [&](unsigned mask, uint64_t version) {
    updates.clear();
    for (unsigned i = 0; i < 2; ++i)
      if (mask & (1u << i)) updates.push_back({i, 0, std::make_shared<int>(1)});
    merge(history, updates, mask, 0, version);
    assert(history.size() == 2 && !history[0].held && !history[1].held);
  };
  apply(3, 1);
  apply(1, 2); // CPU fallback or lost upload
  assert(history[0].version == 2 && history[1].version == 1);
  apply(2, 3);
  assert(updates[0].version == 2 && !updates[0].held && updates[1].version == 3);
  apply(1, 4);
  assert(updates[0].version == 4 && updates[1].version == 3);
  assert(cache_only(false, 7, 8, true) && cache_only(true, 8, 8, true));
  assert(cache_only(false, 8, 8, false) && !cache_only(false, 8, 8, true));
  DeliveryWatch watch;
  assert(!watch.stalled(true, false, 1));
  assert(!watch.stalled(true, false, 1000000000));
  assert(watch.stalled(true, false, 1000000001));
  assert(!watch.stalled(true, false, 2000000001));
  assert(!watch.stalled(true, true, 2000000002));
  assert(!watch.stalled(true, false, 2000000003));
  assert(!watch.stalled(false, false, 4000000000));
  assert(!watch.stalled(true, false, 5000000000));
  Frame partial{};
  partial.count = 2;
  partial.changed = 3;
  partial.layers[1].slot = 1;
  omit_failed(partial, 1);
  assert(partial.cache_only && partial.count == 1 && partial.changed == 2 && partial.layers[0].slot == 1);
  Frame f{};
  f.width = 2007;
  f.height = 2853;
  f.serial = 1;
  f.count = 2;
  f.layers[0] = {{0,1920,1080,7680},{},{0,0,1920,1080},{0,0,2007,2853},0,1,0x42475241,0,1};
  f.layers[1] = {{0,2007,2853,8192},{},{0,0,2007,2853},{0,0,2007,2853},1,0,0x42475241,0,2};
  constexpr uint64_t ram = 8192 * 2853;
  assert(valid(f, ram));
  assert(!valid(f, ram - 256));
  f.layers[0].slot = 1;
  assert(!valid(f, ram));
  f.layers[0].slot = 0;
  f.layers[0].src[0] = UINT32_MAX;
  assert(!valid(f, ram));
  f.layers[0] = {{0,1920,1080,3840},{4147200,960,540,3840},{0,0,1920,1080},{0,0,2007,2853},2,1,0x78343230,1,3};
  assert(valid(f, ram));
  f.layers[0].uv.stride = 1920;
  assert(!valid(f, ram));
  f.layers[0].uv.stride = 3840;
  f.layers[0].uv.at = UINT64_MAX;
  assert(!valid(f, ram));
  f.count = 5;
  assert(!valid(f, ram));
  puts("65536 mask transitions and display layouts OK");
}
