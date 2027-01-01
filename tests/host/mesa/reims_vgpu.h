// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
using RvgAndroidAhbReleaseFn = void (*)(void*, int32_t, bool);
struct RvgAndroidAhbSink {
  void* ctx;
  uint64_t usage;
  uint32_t max_images;
  void (*present)(void*, const void*, void*, int32_t, int64_t, RvgAndroidAhbReleaseFn, void*);
  void (*retire_ring)(void*, const void*);
};
