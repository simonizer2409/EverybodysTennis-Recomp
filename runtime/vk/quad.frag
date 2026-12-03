#version 450
#extension GL_GOOGLE_include_directive : require
precision highp float;
layout(std140, set = 0, binding = 0) uniform QB { vec4 qp, cg0, cg1, cg2; };
layout(set = 0, binding = 1) uniform sampler2D tx;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 o;
#include "fin.glsl"
void main() { vec4 c = texture(tx, uv); o = fin(vec4(c.rgb, qp.x < 0.0 ? c.a : qp.x), uv); }
