// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>

namespace idroid::planes {
// Duo SwapEnd captures (development log 5.185). Slots are not z order.
// A blank bit takes precedence even if a stale IOSurface name accompanies it.
constexpr unsigned order[] = {0, 2, 3, 1};
constexpr uint32_t active(uint32_t previous, uint32_t change, uint32_t clear, uint32_t visible) {
  return ((previous & ~change) | (change & visible)) & ~clear & 15;
}
struct Image {
  uint64_t at;
  uint32_t width, height, stride;
};
struct Layer {
  Image y, uv;
  uint32_t src[4], dst[4];
  uint32_t slot, turn, format, matrix, surface;
};
struct Frame {
  uint32_t display, swap, width, height, count, changed;
  uint64_t previous, serial;
  Layer layers[4];
  uint64_t versions[4]{}, not_before_ns = 0;
  uint32_t cache_only = 0;
};
// A dropped reply does not invalidate pixels. A dropped upload does.
constexpr bool retained(unsigned active, unsigned slot, uint64_t stored, uint64_t required) {
  return slot < 4 && (active & (1u << slot)) && required && stored == required;
}
constexpr bool ten(uint32_t f) { return f == 0x78343230 || f == 0x78663230; }
constexpr bool video(uint32_t f) { return ten(f) || f == 0x34323076 || f == 0x34323066; }
constexpr bool fits(Image p, uint64_t size, unsigned bytes) {
  return bytes && p.width && p.height && p.width <= 8192 && p.height <= 8192 &&
         p.stride >= p.width * bytes && p.stride <= 131072 && !(p.stride % bytes) &&
         p.at <= size && uint64_t(p.height - 1) * p.stride + p.width * bytes <= size - p.at;
}
constexpr bool valid(const Frame& f, uint64_t size) {
  if (!f.serial || f.display >= 2 || f.count > 4 || !f.width || !f.height ||
      f.width > 4096 || f.height > 4096 || f.changed > 15) return false;
  unsigned seen = 0;
  for (unsigned i = 0; i < f.count; ++i) {
    const auto& l = f.layers[i];
    if (!l.surface || l.slot >= 4 || (seen & (1u << l.slot)) || l.turn > 3 ||
        !l.src[2] || !l.src[3] || !l.dst[2] || !l.dst[3] ||
        uint64_t(l.src[0]) + l.src[2] > l.y.width || uint64_t(l.src[1]) + l.src[3] > l.y.height ||
        l.dst[0] >= f.width || l.dst[1] >= f.height || l.dst[2] > 8192 || l.dst[3] > 8192) return false;
    seen |= 1u << l.slot;
    if (video(l.format)) {
      unsigned b = ten(l.format) ? 2 : 1;
      if (!fits(l.y, size, b) || !fits(l.uv, size, b * 2) ||
          l.uv.width != (l.y.width + 1) / 2 || l.uv.height != (l.y.height + 1) / 2) return false;
    } else if ((l.format != 0x42475241 && l.format != 0x52474241 && l.format != 32) ||
               !fits(l.y, size, 4)) return false;
  }
  return true;
}
}  // namespace idroid::planes
