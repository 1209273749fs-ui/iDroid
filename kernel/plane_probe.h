// SPDX-License-Identifier: GPL-3.0-or-later

// What --planes learns. Core Animation's server says of each picture it would hand to the display
// as a layer of its own ("detach") whether it did, and if not, why, by numbers it leaves with the
// picture's surface. They are
// counted here, for a line every two seconds; so are the swaps, by what they carry. Each line says
// from when to when it counted, in the seconds of /proc/uptime, so a test takes its own alone.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string_view>

namespace idroid {

inline constexpr uint64_t kPlanesEveryMs = 2000;
inline uint64_t planes_now_ms() {
  struct timespec now;
  clock_gettime(CLOCK_BOOTTIME, &now);
  return static_cast<uint64_t>(now.tv_sec) * 1000 + static_cast<uint64_t>(now.tv_nsec) / 1000000;
}

// What IOSurface.framework's IOSurfaceSetDetachModeCode(surface, mask, code) says of a picture, one
// field each for who decides in turn: the renderer (bits 0-15), the window server (16-31) and the
// display (32-47). 0 is yes, anything else the number of a reason; the names of the numbers are
// three tables in QuartzCore. Calls `each` with the name of each field the call sets, and its number.
template <class Each>
void detach_codes(uint64_t mask, uint64_t code, Each each) {
  constexpr const char* kWho[] = {"drawn", "server", "display"};
  for (int i = 0; i < 3; ++i)
    if ((mask >> (16 * i) & 0xFFFF) == 0xFFFF) each(kWho[i], static_cast<unsigned>(code >> (16 * i) & 0xFFFF));
}

// Counts of a few names. Not thread safe: its owner holds a lock.
class NameCounts {
 public:
  void add(std::string_view name) {
    if (name.empty()) return;
    name = name.substr(0, sizeof Entry{}.name - 1);
    for (Entry& e : entries_) {
      if (!e.count) {
        memcpy(e.name, name.data(), name.size());
        e.name[name.size()] = 0;
      } else if (name != e.name) {
        continue;
      }
      ++e.count;
      return;
    }
    ++others_;
  }

  // Writes "a=12 | b=3" into `out`, and starts again.
  void take(char* out, size_t room) {
    size_t n = 0;
    out[0] = 0;
    const auto put = [&](const char* name, uint32_t count) {
      const int wrote = snprintf(out + n, room - n, "%s%s=%u", n ? " | " : "", name, count);
      if (wrote > 0) n = std::min(room - 1, n + static_cast<size_t>(wrote));
    };
    for (const Entry& e : entries_)
      if (e.count) put(e.name, e.count);
    if (others_) put("others", others_);
    *this = {};
  }

 private:
  struct Entry {
    char name[56];
    uint32_t count;
  };
  Entry entries_[24] = {};
  uint32_t others_ = 0;
};

// Whether a layer is the whole panel, one pixel to one: the GPU's host shows such a one as it is.
// A rectangle of no width is the whole of its surface, or of the panel.
inline bool whole_panel(const uint32_t src[4], const uint32_t dst[4], uint32_t width, uint32_t height, uint32_t panel_w,
                        uint32_t panel_h) {
  const auto whole = [](const uint32_t r[4], uint32_t w, uint32_t h) {
    return !r[2] || !r[3] || (!r[0] && !r[1] && r[2] == w && r[3] == h);
  };
  return width == panel_w && height == panel_h && whole(src, width, height) && whole(dst, panel_w, panel_h);
}

}  // namespace idroid
