// SPDX-License-Identifier: GPL-3.0-or-later
#version 460
// One full-screen layer. FROM says where its constants are read: 0 the shader's own text, 1 the
// address the translator's way (a 32-bit pair and a carry at each read), 2 a plain buffer
// reference, 3 a uniform buffer, 4 a storage buffer, 5 push constants. READS is how many vec4.
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference_uvec2 : require
#extension GL_EXT_scalar_block_layout : require
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
layout(set = 0, binding = 0) uniform sampler2D tex;
layout(set = 0, binding = 1, std140) uniform U { vec4 v[16]; } u;
layout(set = 0, binding = 2, std430) readonly buffer S { vec4 v[16]; } s;
#ifdef FETCH
layout(input_attachment_index = 0, set = 0, binding = 3) uniform subpassInput under;
#endif
layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer One { vec4 v; };
layout(buffer_reference, std430, buffer_reference_align = 16) readonly buffer All { vec4 v[16]; };
layout(push_constant) uniform P { uvec2 at; uvec2 below; vec4 v[7]; } p;
vec4 k(uint i) {
#if FROM == 1
  uint carry;
  uint lo = uaddCarry(p.below.x, i * 16u + 0x80000000u, carry);
  return One(uvec2(lo, p.below.y + carry)).v;
#elif FROM == 2
  return All(p.at).v[i];
#elif FROM == 3
  return u.v[i];
#elif FROM == 4
  return s.v[i];
#elif FROM == 5
  return p.v[i];
#else
  return vec4(0.01 + 0.001 * float(i));
#endif
}
void main() {
  vec4 c = vec4(uv, 0.25, 0.5);
#ifdef SAMPLES
  c = vec4(0.0);
  for (int i = 0; i < SAMPLES; i++) c += texture(tex, uv + float(i) * 0.0007) * (1.0 / float(SAMPLES));
#endif
#if READS > 0
  vec4 sum = vec4(0.0);
#define R(i) if (i < READS) sum += c * k(i) + k(i).wzyx;
  R(0) R(1) R(2) R(3) R(4) R(5) R(6) R(7) R(8) R(9) R(10) R(11) R(12) R(13) R(14) R(15)
  c += sum * 0.01;
#endif
  color = vec4(c.rgb * 0.5, 0.5);
#ifdef FETCH
  color += subpassLoad(under) * 0.5;
#endif
}
