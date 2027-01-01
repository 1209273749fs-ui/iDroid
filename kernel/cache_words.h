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

// SpringBoard's -[SBSwitcherGenieAttributes meshContainerOutset]: an app opens and closes in a layer
// with a mesh, all of which Core Animation draws off screen several times a frame, with a clear
// border of 392x588 points about it where the window is the cover display's size and none
// elsewhere. The cover display's size is compared with the main screen's, worked out once as
// SpringBoard starts, and that is the cover display's here whichever one is in use: so the inner
// display's 2853x2007 pixels were drawn as 4032x3776. Compared instead is the window's own size,
// which the function has in d8 and d9 from its first lines on (windowSize, and only where it fills
// its container does it get this far), the short side first: fminnm d0, d8, d9; fmaxnm d1, d8, d9;
// nop. Elsewhere the border becomes 8 points each way and not none, with which the slanted sides
// of the app came out jagged: fmov v2.2d, #8.0.
// Found, and both changes written, by hugo (jaredwang/iDroid b805018, GPL-3.0-or-later,
// PORTING-LOG.md, islands-8), there as patches of the prepared cache.
inline constexpr CacheWord kBorderOfItsOwnScreen[] = {
    {0x224F6E69C, 0x94C7A78D, 0x1E697900},
    {0x224F6E6A0, 0x4EA21C40, 0x1E696901},
    {0x224F6E6A4, 0x4EA31C61, 0xD503201F},
    {0x224F6E714, 0x3DC00102, 0x6F01F402},
};

// CA::WindowServer::AppleInternalDisplay::display_supports_rotation_p: a display that says it turns
// layers (IOMFBSupportsRotation) turns only those of a compressed format. Surfaces here are all
// rows of pixels, so every layer a quarter turn from the panel's own way, which is how the inner
// display shows an upright app, would be refused. Who puts the layers together here reads either:
// the branch for an uncompressed one (b.eq) is left out (nop).
inline constexpr CacheWord kTurnPlainLayers[] = {
    {0x1843C9500, 0x54000140, 0xD503201F},
};

inline bool cache_words_known(const char* machine, const char* build) {
  return machine && build && !strcmp(machine, "iPhone19,4") && !strcmp(build, kCacheWordsBuild);
}
inline bool g_copy_images_once = false;  // this boot's; set before launchd starts
inline bool g_border_of_its_own_screen = false;  // the same

}  // namespace idroid
