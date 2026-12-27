// SPDX-License-Identifier: GPL-3.0-or-later
// A wallpaper's slow colours with icons' hard edges on it: content a GPU compresses in part.
#version 450
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
void main() {
    vec3 wall = 0.5 + 0.5 * cos(6.28 * (uv.xyx * vec3(1.0, 0.7, 0.4) + vec3(0.0, 0.3, 0.6)));
    vec2 cell = fract(uv * vec2(8.0, 11.0));
    vec2 id = floor(uv * vec2(8.0, 11.0));
    bool icon = all(greaterThan(cell, vec2(0.25))) && all(lessThan(cell, vec2(0.75)));
    vec3 tint = fract(sin(dot(id, vec2(12.9898, 78.233)) + vec3(0.0, 1.0, 2.0)) * 43758.5453);
    float stripe = step(0.5, fract((cell.x + cell.y) * 12.0));
    color = vec4(icon ? mix(tint, vec3(1.0), 0.4 * stripe) : wall, 1.0);
}
