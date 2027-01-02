// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>
#include "reims_graphics_wire.h"

// Probe the texture path used by the guest, not a fill on the deferred cache itself.
namespace tmprobe {
constexpr unsigned width = 1920, height = 1080, pitch = width * 4;
constexpr unsigned visible = pitch * height;
constexpr unsigned block = 16384;
constexpr unsigned allocation = pitch * 1088;
static_assert(allocation % block == 0 && visible < allocation);

struct Use {
  RgfxOpHeader op;
  RgfxOpSurfaceUse body;
};
struct Copy {
  RgfxCommandBuffer cb;
  Use source, dest;
  RgfxOpHeader begin, op;
  RgfxBlitOpCopyTextureRegion region;
  RgfxOpHeader end;
};
static_assert(sizeof(Use) == 32 && sizeof(Copy) == 248);

constexpr Copy copy(uint64_t queue, uint64_t src, uint64_t dst) {
  Copy p{};
  p.cb.header = {RGFX_CMD_COMMAND_BUFFER, sizeof p, 1};
  p.cb.queue_obj_id = queue;
  p.cb.cb_obj_id = queue + 5;
  p.cb.op_bytes = sizeof p - sizeof p.cb;
  p.source = {{RGFX_OP_SURFACE_USE, 0, sizeof(Use)}, {src, 1, RGFX_SURFACE_USE_REFILL, 0}};
  p.dest = {{RGFX_OP_SURFACE_USE, 0, sizeof(Use)},
            {dst, 1, RGFX_SURFACE_USE_WRITES | RGFX_SURFACE_USE_REFILL, 0}};
  p.begin = {RGFX_OP_ENCODER_BEGIN_BLIT, 0, sizeof p.begin};
  p.op = {RGFX_OP_BLIT_COPY_TEXTURE_REGION, 0, sizeof p.op + sizeof p.region};
  p.region.source_texture_obj_id = queue + 3;
  p.region.destination_texture_obj_id = queue + 4;
  p.region.source_size_width = width;
  p.region.source_size_height = height;
  p.region.source_size_depth = 1;
  p.end = {RGFX_OP_ENCODER_END, 0, sizeof p.end};
  return p;
}

// Match the bundle's createTextureFromIOSurface including the surface facts tail.
// A generic texture over a buffer does not carry the surface's identity.
struct SurfaceTexture {
  RgfxTextureFromIOSurface texture;
  RgfxSurfaceFacts facts;
};
static_assert(offsetof(SurfaceTexture, facts) == RGFX_SURFACE_FACTS_OFFSET);
constexpr SurfaceTexture texture(uint64_t id, uint64_t resource, uint64_t buffer, uint32_t surface) {
  SurfaceTexture msg{};
  auto& t = msg.texture;
  t.header = {RGFX_CMD_TEXTURE_FROM_IOSURFACE, sizeof msg, 0};
  t.obj_id = id;
  t.resource_id = resource;
  t.buffer_obj_id = buffer;
  t.iosurface_id = surface;
  t.writers_offset = RGFX_SURFACE_NO_WRITERS;
  t.bytes_per_row = pitch;
  t.desc.pixel_format = 70; // MTLPixelFormatRGBA8Unorm
  t.desc.texture_type = 2;
  t.desc.width = width;
  t.desc.height = height;
  t.desc.depth = t.desc.mipmap_level_count = t.desc.array_length = t.desc.sample_count = 1;
  t.desc.usage = 1;
  t.desc.swizzle = 0x05040302;
  msg.facts.surface_pixel_format = 0x52474241; // RGBA
  msg.facts.width = width;
  msg.facts.height = height;
  return msg;
}

// High-contrast asymmetric bytes. Padding must retain its original sentinel.
constexpr uint8_t pattern(size_t i) {
  return uint8_t((i % pitch) * 17 + (i / pitch) * 31 + 7);
}
constexpr bool layout_check() {
  auto p = copy(12, 32, 64);
  auto m = texture(p.region.source_texture_obj_id, 1, 14, 15);
  return m.texture.header.size == sizeof m && m.texture.iosurface_id == 15 &&
         m.texture.bytes_per_row * m.facts.height == visible &&
         m.texture.writers_offset == RGFX_SURFACE_NO_WRITERS &&
         p.cb.op_bytes == p.source.op.len + p.dest.op.len + p.begin.len + p.op.len + p.end.len &&
         p.source.body.block_offset == 32 && p.dest.body.block_offset == 64 &&
         !(p.source.body.flags & RGFX_SURFACE_USE_WRITES) &&
         (p.dest.body.flags & RGFX_SURFACE_USE_WRITES) &&
         p.region.source_texture_obj_id != p.region.destination_texture_obj_id &&
         p.region.source_size_width * p.region.source_size_height * 4 == visible &&
         pattern(0) != pattern(1) && pattern(0) != pattern(pitch);
}
static_assert(layout_check());
} // namespace tmprobe
