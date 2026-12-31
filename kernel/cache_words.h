// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <cstring>

namespace idroid {

// A word of the shared cache that a boot may want otherwise: changed in the process's copy of the
// pages (kernel/loader.cpp), not in the prepared cache, so that which it is can be chosen as the
// system starts.
struct CacheWord {
  uint64_t addr;
  uint32_t was, now;
};
// The build whose addresses the lists of these are.
inline constexpr const char* kCacheWordsBuild = "24B91034";  // V68AP, iPhone Duo

// CA::OGL::MetalContext::update_image has two ways to give an image to the GPU. One whose bytes
// and rows are aligned as the device's linear textures are is drawn from where it lies: a buffer
// over its memory (newBufferWithBytesNoCopy) and a texture over that. Any other is copied once
// into a texture of its own. The first is free where the GPU reads the process's memory. Here it
// does not: that buffer has a copy of its own (reims-vgpu's RgfxMemoryShadow), and every commit
// that draws the image reads all of its bytes again to see whether they changed, which took up
// to 8% of the compositor. The picture never changes, and a texture made for it is in the GPU's own
// layout, which it samples faster than rows. So the test for the first way, whose first step is
// "has it any bytes" (cbz x22), goes on to the second at once (b).
inline constexpr CacheWord kCopyImagesOnce[] = {
    {0x1843825A8, 0xB4000456, 0x14000022},
};

inline bool cache_words_known(const char* machine, const char* build) {
  return machine && build && !strcmp(machine, "iPhone19,4") && !strcmp(build, kCacheWordsBuild);
}
inline bool g_copy_images_once = false;  // this boot's; set before launchd starts

}  // namespace idroid
