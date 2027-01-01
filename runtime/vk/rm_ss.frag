#version 450
#extension GL_GOOGLE_include_directive : require
// GEO: which way the boards face, once per pixel; else: the shadow on them, and how far away they are. As its own step
// because boards are thin: together with their picture nearly every pixel would look for its shadow several times.
layout(location = 0) out vec4 o;
#ifdef GEO
layout(location = 4) in vec4 inrm;
void main() { o = vec4(normalize(inrm.xyz) * 0.5 + 0.5, 1.0); }
#else
#include "rm.glsl"
layout(set = 0, binding = 1) uniform sampler2D tx;  // GEO; its depth is in matt
layout(push_constant) uniform PC { vec4 m0, m1; };
#include "rm_sun.glsl"
void main() {
    ivec2 c = ivec2(gl_FragCoord.xy);
    vec4 g = texelFetch(tx, c, 0);
    o = vec4(1.0, 60000.0, 0.0, 1.0);
    if (g.a < 0.5) return;
    vec2 p = gl_FragCoord.xy / res.x * 512.0;
    vec3 ray = ray0.xyz + p.x * rayx.xyz + p.y * rayy.xyz;
    float w = dot(pz, vec4(cam.xyz, 1.0)) / (texelFetch(matt, c, 0).r - dot(pz.xyz, ray));
    vec4 zz = textureGather(pre, gl_FragCoord.xy / res.x, 3);
    o.y = w;
    if (max(max(zz.x, zz.y), max(zz.z, zz.w)) < w * 0.94 - 0.15) return;  // something stands in front
    o.x = sun_shadow(cam.xyz + w * ray, normalize(g.xyz * 2.0 - 1.0), false, 0.0);
}
#endif
