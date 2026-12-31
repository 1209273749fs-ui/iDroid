// SPDX-License-Identifier: GPL-3.0-or-later

// Keeps the pages of iOS's shared cache that many processes use from the host's memory reclaim.
//
// Every guest process maps the same cache files. To learn whether one page of them was used, the
// host's reclaim walks the page tables of each process that maps it, over a hundred: on a phone
// more than half of kswapd0's time went there as iOS started, and what it dropped was read back
// soon. A locked page is on none of the lists it walks, whoever maps it. An app may not lock that
// much, so a root daemon beside the app runs `ikernel --hold-cache` (tools/xring-ksu-module).
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace idroid::cache_hold {

constexpr size_t kBlockPages = 16;        // locked together, or the ranges would be too many
constexpr uint32_t kMinShare = 8 * 16;    // of a block: as if 8 processes mapped each of its pages

struct Block {
  uint32_t file, index;  // the index-th block of the file-th file
  uint32_t share;        // the sum of how many times each of its pages is mapped
};

// The most shared blocks, at most `cap` of them, in the files' order.
inline std::vector<Block> pick(std::vector<Block> all, size_t cap) {
  std::erase_if(all, [](const Block& b) { return b.share < kMinShare; });
  const auto more = [](const Block& a, const Block& b) {
    if (a.share != b.share) return a.share > b.share;
    return a.file != b.file ? a.file < b.file : a.index < b.index;
  };
  if (all.size() > cap) {
    std::nth_element(all.begin(), all.begin() + static_cast<ptrdiff_t>(cap), all.end(), more);
    all.resize(cap);
  }
  std::sort(all.begin(), all.end(), [](const Block& a, const Block& b) {
    return a.file != b.file ? a.file < b.file : a.index < b.index;
  });
  return all;
}

// Whether to hold, from what the host could free with nothing held. It lets go long before the host
// has to end processes, and holds again only once there is clearly room. With all of it held, what is
// left to the host as it lets go is still over 1.2 GB.
constexpr uint64_t kLetGoBelow = 1600ull << 20, kHoldAbove = 2200ull << 20;
constexpr bool hold_now(bool holding, uint64_t available, uint64_t held) {
  return holding ? available + held >= kLetGoBelow : available >= kHoldAbove;
}

// Of the pages locked on the whole host, those held by this: `least` is the fewest ever seen, the
// host's own, and nobody holds more than the most `run` takes.
constexpr long held_of_locked_kb(long locked, long least) {
  return std::clamp(locked - least, 0L, 1024L * 1024);
}

// argv after --hold-cache: the cache's directory, the most to hold in MiB, a file that keeps which
// blocks were picked, the process to end with. Returns the exit status.
int run(int argc, char** argv);

}  // namespace idroid::cache_hold
