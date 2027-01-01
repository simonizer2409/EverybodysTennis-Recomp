#version 450
#extension GL_GOOGLE_include_directive : require
#include "rm.glsl"
// the scenery upside down, as the smooth water shows it (list of remaster_geo.inc)
layout(location = 0) in vec3 ip; layout(location = 1) in vec2 iuv; layout(location = 2) in vec4 ic;
layout(location = 0) out vec2 uv; layout(location = 1) out vec4 col; layout(location = 3) out vec3 wp; layout(location = 4) out vec4 nrm;
void main() { gl_Position = mirror_pos(ip); uv = iuv; col = vec4(ic.rgb, 1.0); wp = ip; nrm = vec4(0.0); }
