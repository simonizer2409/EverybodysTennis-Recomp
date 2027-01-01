#version 450
#extension GL_GOOGLE_include_directive : require
#include "rm.glsl"
layout(location = 0) in vec3 ip; layout(location = 1) in vec2 iuv; layout(location = 2) in vec4 ic;
layout(location = 0) out vec2 uv;
void main() { vec3 p = shadow_pos(ip); gl_Position = vec4(p.xy * 2.0 - 1.0, clamp(p.z, 0.001, 1.0), 1.0); uv = iuv; if (ic.a < 0.5) gl_Position = vec4(3.0, 3.0, 0.5, 1.0); }  // far away: only for the mirror
