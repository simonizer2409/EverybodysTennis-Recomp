#version 450
#extension GL_GOOGLE_include_directive : require
layout(std140, set = 0, binding = 0) uniform CB { vec4 envc, fogc, fixa, texs, texr; ivec4 f0, f1, f2; vec4 vp; };
layout(set = 0, binding = 1) uniform sampler2D tx;
#include "rm.glsl"
#ifdef SKY
#else
layout(location = 0) in vec2 iuv; layout(location = 1) in vec4 icol; layout(location = 3) in vec3 wp; layout(location = 4) in vec4 inrm;
#endif
layout(location = 0) out vec4 o;  // linear light, distance from the eye
void main() {
#ifdef SKY
    vec2 s = (gl_FragCoord.xy / f0.x * 512.0 - 256.0) / MIR + vec2(240.0, 136.0);
    vec3 d = normalize(ray0.xyz + s.x * rayx.xyz + s.y * rayy.xyz);
    d.y = -max(abs(d.y), 0.004);
    vec3 c = sky_col(d);
    // soft clouds, as the game has them all around
    vec2 q = d.xz / (0.16 - d.y) * 1.7 + vec2(cam.w * 0.006, 0.0);
    float n = vnoise(q) * 0.5 + vnoise(q * 2.1 + 7.0) * 0.27 + vnoise(q * 4.3 + 3.0) * 0.15 + vnoise(q * 8.9) * 0.08;
    c = mix(c, vec3(0.80, 0.86, 0.93), 0.80 * smoothstep(0.48, 0.70, n)) * mix(vec3(0.55, 0.68, 0.76), vec3(0.34, 0.50, 0.66), smoothstep(0.05, 0.6, -d.y));  // deeper than the sky itself: the water keeps its colour
    o = vec4(c, 300.0);
#else
    if (wp.y > sky.w) discard;  // below the water
    vec4 t = f0.x != 0 ? texture(tx, iuv) : vec4(1.0);
    if (f1.y != 0 && t.a < 0.45) discard;
    vec3 c = min(t.rgb * icol.rgb * (f0.w != 0 ? 2.0 : 1.0), 1.0), eye = vec3(cam.x, 2.0 * sky.w - cam.y, cam.z);
    vec3 n = dot(inrm.xyz, inrm.xyz) > 0.1 ? normalize(inrm.xyz) : normalize(cross(dFdx(wp), dFdy(wp)));
    if (dot(n, eye - wp) < 0.0) n = -n;
    float nl = max(dot(n, sun.xyz), 0.0), sh = 1.0;
    if (nl > 0.0) {
        vec3 q = shadow_pos(wp + n * 0.05 + sun.xyz * 0.06);
        if (all(greaterThan(q.xy, vec2(0.0))) && all(lessThan(q.xy, vec2(1.0)))) sh = textureLod(shc, q, 0.0);
    }
    vec3 E = mix(bounce.rgb, sky.rgb, 0.5 - 0.5 * n.y) + suncol.rgb * nl * sh;
    if (f1.x == 0) E = mix(E, vec3(0.85), 0.35);  // painted light
    o = vec4(to_lin(c) * E * vp.x, 1.0 / gl_FragCoord.w);
#endif
}
