#version 450
#extension GL_GOOGLE_include_directive : require
#include "rm.glsl"
// plants and small things (remaster_plants.inc); SHADOW: seen from the sun
layout(location = 0) in vec3 ip; layout(location = 1) in vec4 in_; layout(location = 2) in vec4 ic;
layout(location = 3) in vec2 iuv; layout(location = 4) in vec2 is_;
layout(location = 0) out vec2 uv;
#ifndef SHADOW
layout(location = 1) out vec4 col; layout(location = 2) out float fog;
layout(location = 3) out vec3 wp; 
#ifdef FLOOR
layout(location = 4) centroid out vec4 nrm; layout(location = 5) centroid out vec4 base;
#else
layout(location = 4) out vec4 nrm; layout(location = 5) out vec4 base;
#endif
#endif
void main() {
    float t = cam.w, a = is_.y + ip.x * 0.5 + ip.z * 0.3;
    float gust = 0.55 + 0.45 * sin(t * 0.43 + ip.x * 0.12 + ip.z * 0.17);
    vec3 p = ip + is_.x * vec3(0.5 * gust + 0.6 * gust * sin(t * 1.5 + a), 0.18 * sin(t * 2.7 + a * 1.7), 0.35 * sin(t * 1.1 + a * 1.3) + 0.15 * sin(t * 4.1 + a * 2.0));
#ifdef SHADOW
    vec3 s = shadow_pos(p); gl_Position = vec4(s.xy * 2.0 - 1.0, clamp(s.z, 0.001, 1.0), 1.0); uv = vec2(0.0);
#else
    vec4 q = vec4(p, 1.0);
    float w = dot(px2, q);
#ifdef MIRROR
    gl_Position = mirror_pos(p);
#else
    gl_Position = vec4(dot(px0, q) / 256.0 - w, dot(px1, q) / 256.0 - w, dot(pz, q), w);
#endif
    uv = iuv; col = vec4(ic.rgb, 1.0); fog = 1.0; wp = p; base = ic;
#ifdef FLOOR
    nrm = vec4(in_.xyz, 0.0);
#else
    nrm = vec4(in_.xyz * (dot(in_.xyz, cam.xyz - p) < 0.0 ? -1.0 : 1.0), 1.0);
#endif
#endif
}
