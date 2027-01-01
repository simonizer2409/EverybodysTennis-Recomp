#version 450
#extension GL_GOOGLE_include_directive : require
#include "rm.glsl"
layout(location = 0) out vec4 o;
void main() {
    vec4 g = texelFetch(pre, ivec2(gl_FragCoord.xy), 0);
    bool none = dot(g.xyz, g.xyz) < 0.1;
    float k = 512.0 / res.y, w = none ? 80.0 : g.w, noise = ign(gl_FragCoord.xy);
    vec2 p = gl_FragCoord.xy * k;
    vec3 ray = ray0.xyz + p.x * rayx.xyz + p.y * rayy.xyz, P = cam.xyz + w * ray, N = g.xyz;
    float occ = 0.0;
    if (!none && opt.y > 0.0) {
        // two sizes: contact edges and the wider darkening below benches, pots, umbrellas
        int na = LITE != 0 ? 8 : 14;
        for (int i = 0; i < na; i++) {
            float r = (i & 1) == 0 ? 0.35 : 1.1, a = 6.2831853 * (noise + float(i) * 0.618034), z = (float(i) + 0.5) / float(na), q = sqrt(1.0 - z * z);
            vec3 d = vec3(q * cos(a), z, q * sin(a));
            vec3 up = abs(N.y) < 0.95 ? vec3(0, 1, 0) : vec3(1, 0, 0), T = normalize(cross(up, N)), B = cross(N, T);
            vec4 S = vec4(P + N * 0.02 + (T * d.x + N * d.y + B * d.z) * r * mix(0.25, 1.0, fract(noise * 7.0 + float(i) * 0.37)), 1.0);
            float sw = dot(px2, S);
            vec2 sp = vec2(dot(px0, S), dot(px1, S)) / sw;
            vec4 h = textureLod(pre, sp / 512.0, 0.0);
            if (dot(h.xyz, h.xyz) < 0.1) continue;
            float dz = sw - h.w;
            occ += step(0.03, dz) * smoothstep(0.0, 1.0, r * 1.2 / max(dz, 0.001)) * (0.5 + 0.5 * d.y);
        }
        occ /= 9.0 * float(na) / 14.0;
    }
    // light shafts: how much of the way to the eye lies in the sun
    float lit = 0.0, len = min(length(ray) * w, 60.0);
    vec3 dir = normalize(ray);
    int ns = LITE != 0 ? 10 : 20;
    for (int i = 0; i < ns; i++) {
        vec3 q = shadow_pos(cam.xyz + dir * len * (float(i) + noise) / float(ns));
        lit += any(lessThan(q.xy, vec2(0.0))) || any(greaterThan(q.xy, vec2(1.0))) ? 1.0 : step(textureLod(shz, q.xy, 0.0).r, q.z + 0.0006);
    }
    o = vec4(clamp(1.0 - occ, 0.0, 1.0), lit / float(ns), 0.0, 1.0);
}
