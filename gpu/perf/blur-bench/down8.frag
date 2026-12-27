// SPDX-License-Identifier: GPL-3.0-or-later
// The mean of 8x8 texels, from sixteen bilinear samples.
#version 450
layout(location = 0) in vec2 uv;
layout(location = 0) out mediump vec4 color;
layout(binding = 0) uniform mediump sampler2D image;
layout(push_constant) uniform Push { vec2 texel; };
void main() {
    mediump vec4 sum = vec4(0.0);
    for (int y = -3; y <= 3; y += 2)
        for (int x = -3; x <= 3; x += 2) sum += texture(image, uv + vec2(x, y) * texel);
    color = sum * 0.0625;
}
