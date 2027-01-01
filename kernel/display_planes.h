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
// Logical history advances independently of transport and producer wait success.
template<class Layers>
void merge(Layers& history, Layers& updates, unsigned change, unsigned clear, uint64_t version) {
  unsigned old = 0, fresh = 0;
  for (const auto& l : history) old |= 1u << l.slot;
  for (auto& l : updates) {
    fresh |= 1u << l.slot;
    l.version = version;
  }
  const unsigned visible = active(old, change, clear, fresh);
  Layers merged;
  for (unsigned slot : order) {
    if (!(visible & (1u << slot))) continue;
    const auto& src = (change & (1u << slot)) ? updates : history;
    for (const auto& l : src) if (l.slot == slot) merged.push_back(l);
  }
  history = merged;
  for (auto& l : history) l.held.reset();
  updates.swap(merged);
}
constexpr bool cache_only(bool requested, uint64_t start, uint64_t now, bool showing) {
  return requested || start != now || !showing;
}
struct DeliveryWatch {
  uint64_t since = 0;
  bool warned = false;
  bool stalled(bool visible_update, bool submitted, uint64_t now) {
    if (!visible_update || submitted) {
      since = 0;
      warned = false;
    } else if (!since) {
      since = now;
    } else if (now >= since && now - since >= (warned ? 5000000000ull : 1000000000ull)) {
      since = now;
      warned = true;
      return true;
    }
    return false;
  }
};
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
  uint32_t cache_only = 0, pace_hidden = 0;
};
// A CPU fallback copy and the original producer mapping have separate lifetimes.
// A retained snapshot must be uploaded once even when its slot has no new update.
template<class Input, class Restore>
bool append(Frame& f, const Input& l, Restore restore) {
  f.versions[l.slot] = l.version;
  auto& wire = f.layers[f.count++];
  wire = l.wire;
  if (!l.snapshot) return l.mapped;
  if (!wire.surface || !restore(wire)) return false;
  f.changed |= 1u << l.slot;
  return true;
}
// Keep successful uploads even when a sibling could not be synchronized.
inline void omit_failed(Frame& f, unsigned failed) {
  if (!failed) return;
  unsigned n = 0;
  for (unsigned i = 0; i < f.count; ++i)
    if (!(failed & (1u << f.layers[i].slot))) f.layers[n++] = f.layers[i];
  f.count = n;
  f.changed &= ~failed;
  f.cache_only = 1;
}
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
