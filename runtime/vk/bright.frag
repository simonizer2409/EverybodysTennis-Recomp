#version 450
#extension GL_GOOGLE_include_directive : require
precision highp float;
layout(std140, set = 0, binding = 0) uniform QB { vec4 qp, cg0, cg1, cg2; };
layout(set = 0, binding = 1) uniform sampler2D tx;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 o;
#include "fin.glsl"
void main() {  // glow: the bright part of the picture, small
    vec3 s = vec3(0.0); vec2 px = 1.0 / vec2(textureSize(tx, 0));
    for (int j = -1; j <= 1; j++) for (int k = -1; k <= 1; k++) s += textureLod(tx, uv + vec2(k, j) * px * qp.y, 0.0).rgb;
    s /= 9.0;
    if (cg2.y > 0.5) s = dec(s);
    float m = max(s.r, max(s.g, s.b));
    o = vec4(s * clamp((m - 0.7) / 0.3, 0.0, 1.0), 1.0);
}
