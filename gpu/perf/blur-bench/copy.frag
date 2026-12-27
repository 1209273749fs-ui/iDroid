// SPDX-License-Identifier: GPL-3.0-or-later
// One bilinear sample: a copy at the same size, a 2x2 box at half of it.
#version 450
layout(location = 0) in vec2 uv;
layout(location = 0) out mediump vec4 color;
layout(binding = 0) uniform mediump sampler2D image;
void main() { color = texture(image, uv); }
