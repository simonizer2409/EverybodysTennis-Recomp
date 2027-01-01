#version 450
#extension GL_GOOGLE_include_directive : require
precision highp float;
layout(std140, set = 0, binding = 0) uniform CB { vec4 envc, fogc, fixa, texs, texr; ivec4 f0, f1, f2; vec4 vp; };
layout(set = 0, binding = 1) uniform
sampler2D tx;
#include "rm.glsl"
#include "rm_tip.glsl"
// m0: kind (0 fixed scenery, 1 lit by the game, 2 water, 3 light on water, 4 sky, 5 far away), relief, roughness, shine; m1: light through leaves and cloth, metres of its own shadow that do not count, how much brighter
layout(push_constant) uniform PC { vec4 m0, m1; };
layout(location = 0) in vec2 iuv; layout(location = 1) in vec4 icol; layout(location = 2) in float fog;
layout(location = 3) in vec3 wp;
#ifdef PLANT
#ifdef FLOOR
layout(location = 4) centroid in vec4 vnrm; layout(location = 5) centroid in vec4 ibase;  // thin edges: never from outside the plank
#else
layout(location = 4) in vec4 vnrm; layout(location = 5) in vec4 ibase;
#endif
vec4 inrm;
#else
layout(location = 4) in vec4 inrm; layout(location = 5) in vec4 ibase;
#endif
#ifdef DUAL
layout(location = 0, index = 0) out vec4 c0; layout(location = 0, index = 1) out vec4 c1;
#else
layout(location = 0) out vec4 c0;
#endif
bool cmpf(int f, int a, int b) {
    if (f == 0) return false; if (f == 1) return true; if (f == 2) return a == b; if (f == 3) return a != b;
    if (f == 4) return a < b; if (f == 5) return a <= b; if (f == 6) return a > b; return a >= b;
}

#include "rm_sun.glsl"
#ifdef FLOOR
// The shadow on the boards was looked for once per pixel (rm_ss.frag): here only the pixel is chosen that shows this board.
float board_shadow(vec3 p, vec3 n, float w) {
    ivec2 c = ivec2(gl_FragCoord.xy), hi = textureSize(sst, 0) - 1;
    vec2 b = texelFetch(sst, c, 0).xy;
    float d = abs(b.y - w);
    if (d > 0.004 * w) for (int i = 0; i < 4; i++) {
        vec2 v = texelFetch(sst, clamp(c + ivec2[4](ivec2(1, 0), ivec2(-1, 0), ivec2(0, 1), ivec2(0, -1))[i], ivec2(0), hi), 0).xy;
        if (abs(v.y - w) < d) { d = abs(v.y - w); b = v; }
    }
    return d < 0.02 * w ? b.x : sun_shadow(p, n, false, 0.0);
}
#endif
float ggx(float nh, float nv, float nl, float r) {
    float a = r * r, a2 = a * a, d = nh * nh * (a2 - 1.0) + 1.0, k = (r + 1.0) * (r + 1.0) / 8.0;
    return a2 / (3.14159 * d * d) * 0.25 / ((nv * (1.0 - k) + k) * (nl * (1.0 - k) + k));
}
// slopes of the sea at p: long, smooth waves with smaller ones on them, calm areas between ruffled ones; what is smaller than a pixel (fw metres) is left out
vec2 sea(vec2 p, float t, float fw) {
    const float amp[7] = float[7](0.026, 0.034, 0.040, 0.042, 0.036, 0.026, 0.016);
    vec2 s = vec2(0.0), q = p + 1.1 * vec2(vnoise(p * 0.23 + t * 0.06), vnoise(p * 0.23 + 17.0 - t * 0.05));
    float f = 0.8, wind = 0.45 + 1.1 * smoothstep(0.25, 0.8, vnoise(p * 0.075 + vec2(t * 0.02, 3.0)));
    for (int i = 0; i < (LITE != 0 ? 5 : 7); i++) {
        float k = clamp(1.6 - f * fw * 0.55, 0.0, 1.0);
        if (k <= 0.0) break;
        for (int j = 0; j < 2; j++) {
            float a = 0.9 + 1.5 * sin(float(i) * 2.4 + float(j) * 1.9), ph;
            vec2 d = vec2(cos(a), sin(a));
            ph = dot(q, d) * f * (j == 0 ? 1.0 : 1.21) + t * sqrt(f * 9.8) * 0.22 + float(i) * 1.7 + float(j) * 2.6;
            s += d * cos(ph) * amp[i] * 1.05 * k * (i < 2 ? 1.0 : wind);
            q += d.yx * sin(ph) * 0.16 / f;
        }
        f *= 1.72;
    }
    return s;
}
vec3 tex_mean() {  // the colour of the whole picture, without its pattern
    vec3 m = vec3(0.0);
    for (int i = 0; i < 16; i++) m += textureLod(tx, vec2(float(i & 3) + 0.5, float(i >> 2) + 0.5) * 0.25 * texs.xy, 4.0).rgb;
    return m / 16.0;
}
float skinny(vec3 c) {  // is this the colour of skin?
    float hi = max(c.r, max(c.g, c.b)), sat = (hi - min(c.r, min(c.g, c.b))) / max(hi, 0.01);
    return smoothstep(0.10, 0.17, sat) * (1.0 - smoothstep(0.46, 0.60, sat)) * smoothstep(0.0, 0.04, c.r - c.g) * smoothstep(-0.01, 0.03, c.g - c.b) * smoothstep(0.30, 0.45, hi);
}
vec3 bump(vec3 N, vec3 Ng, vec2 p, vec2 g) {  // leans N against a height that grows by g along the picture p
    vec3 dp1 = dFdx(wp), dp2 = dFdy(wp), p2 = cross(dp2, Ng), p1 = cross(Ng, dp1);
    vec2 du1 = dFdx(p), du2 = dFdy(p);
    vec3 T = p2 * du1.x + p1 * du2.x, B = p2 * du1.y + p1 * du2.y;
    return normalize(N - (T / max(length(T), 1e-12) * g.x + B / max(length(B), 1e-12) * g.y) * sign(dot(cross(dp1, dp2), Ng)));
}
void main() {
#ifdef DUAL
    c1 = vec4(0.0);
#endif
#ifdef PLANT
    vec3 fn_ = cross(dFdx(wp), dFdy(wp));  // the side of the leaf that is seen
    if (dot(fn_, cam.xyz - wp) < 0.0) fn_ = -fn_;
    inrm = vec4(dot(vnrm.xyz, fn_) < 0.0 ? -vnrm.xyz : vnrm.xyz, 1.0);
#endif
#if defined FLOOR || defined CLOTH  // shapes that stand still: the shader without all that only figures and water need
    const int kind = 0;
    const float iw = 0.0;
#elif defined PLANT
    const int kind = 1;
    const float iw = 1.0;
#else
    float iw = inrm.w;
    int kind = int(m0.x + 0.5);
    if (kind < 2) kind = iw > 0.5 ? 1 : 0;
#endif
    vec3 V = normalize(cam.xyz - wp);
    vec4 c = clamp(vec4(iw > 0.5 ? ibase.rgb : icol.rgb, icol.a), 0.0, 1.0);
    if (f0.x != 0) {
        vec4 t = texture(tx, iuv * texs.xy);
        if (f0.z == 0) t.a = 1.0;
        if (kind == 2 || (kind == 3 && m0.w > 0.0)) t.rgb = mix(t.rgb, tex_mean() * (kind == 2 ? 1.0 : 0.62), kind == 2 ? 0.92 : 0.66);  // painted waves step back, real ones take their place
        int fn = f0.y;
        if (fn == 0) { c.rgb *= t.rgb; if (f0.z != 0) c.a *= t.a; }
        else if (fn == 1) c.rgb = f0.z != 0 ? mix(c.rgb, t.rgb, t.a) : t.rgb;
        else if (fn == 2) { c.rgb = mix(c.rgb, envc.rgb, t.rgb); if (f0.z != 0) c.a *= t.a; }
        else if (fn == 3) { c.rgb = t.rgb; if (f0.z != 0) c.a = t.a; }
        else { c.rgb = min(c.rgb + t.rgb, 1.0); if (f0.z != 0) c.a *= t.a; }
        if (f0.w != 0) c.rgb = min(c.rgb * 2.0, 1.0);
    }
    c.rgb = min(c.rgb * (1.0 + m1.z * vec3(1.0, 0.88, 0.66)), 1.0);  // lifts dark painted straw and wood
    if (f1.y != 0) { int a = int(c.a * 255.0 + 0.5) & f2.y; if (!cmpf(f1.z, a, f2.x & f2.y)) discard; }
#ifdef PLANT
    if (iuv.y >= 0.0) {  // a leaf: middle rib, veins, a darker rim; they fade before they get smaller than a pixel
        float u = abs(iuv.x), fu = fwidth(iuv.x), fv = fwidth(iuv.y);
        c.rgb *= 1.0 + 0.30 * smoothstep(0.16 + fu, 0.02, u) * clamp(1.5 - fu * 3.0, 0.0, 1.0);
        c.rgb *= 1.0 + 0.09 * sin((iuv.y * 9.0 - u * 2.6) * 6.2832) * clamp(1.4 - (fv * 9.0 + fu * 2.6) * 3.0, 0.0, 1.0);
        c.rgb *= 1.0 - 0.16 * smoothstep(0.75, 1.0, u);
    } else if (iuv.y < -8.5) {  // rope: strands, two around it; iuv.x runs around and along
        float f = fwidth(iuv.x), k = abs(fract(iuv.x) - 0.5) * 2.0;
        c.rgb *= mix(0.92, 0.52 + 0.62 * smoothstep(1.0, 0.45, k), clamp(1.6 - f * 2.0, 0.0, 1.0));
        c.rgb *= 0.88 + 0.24 * vnoise(vec2(iuv.x * 9.0, k * 5.0));
    } else if (iuv.y < -6.5) {  // cloth of the net: weave, stains, a seam of stitches along the rim; -7 the band (iuv.x: metres from its fold), -8 the strap
        bool band = iuv.y > -7.5;
        vec2 q = band ? vec2(wp.x, iuv.x) : vec2(wp.y, 0.047 - abs(wp.x));
        float fw = length(fwidth(q)), d = band ? min(abs(q.y - 0.066), abs(q.y - 0.060)) : abs(q.y - 0.008);
        c.rgb *= 1.0 - 0.10 * smoothstep(0.35, 0.8, vnoise(q * vec2(7.0, 30.0))) - 0.07 * smoothstep(0.4, 0.8, vnoise(q * vec2(31.0, 60.0) + 7.0));
        c.rgb *= 1.0 + 0.10 * (vnoise(q * vec2(900.0, 500.0)) - 0.5) * clamp(1.5 - fw * 900.0, 0.0, 1.0);
        float st = clamp((0.0011 + 0.5 * fw - d) / max(fw, 1e-5), 0.0, min(1.0, 0.0022 / max(fw, 1e-5)));
        c.rgb *= 1.0 - 0.42 * st * mix(0.65, step(0.35, fract(q.x * 90.0)), clamp(1.5 - fw * 180.0, 0.0, 1.0));
    } else if (iuv.y < -5.5) {  // mesh of the net: how much of the pixel the cords cover, so that it never flickers
        vec2 g = vec2(wp.x * 20.0, iuv.x), f = max(fwidth(g), 1e-5), d = abs(fract(g - 0.5) - 0.5);
        const float h = 0.042;
        vec2 cov = clamp((min(d + 0.5 * f, vec2(h)) - max(d - 0.5 * f, vec2(-h))) / f, 0.0, 1.0);
        cov = mix(cov, vec2(2.0 * h), smoothstep(0.4, 0.9, f));
        c.a = 1.0 - (1.0 - cov.x) * (1.0 - cov.y);
    } else {
        float fw = length(fwidth(wp));
        if (iuv.y > -2.5 && iuv.y < -1.5) {  // sand: grains, and holes towards its rim
            float g = hash21(floor(wp.xz * 220.0)), h = vnoise(wp.xz * 26.0) * 0.6 + vnoise(wp.xz * 71.0) * 0.4;
            if (h < smoothstep(0.45, 1.0, iuv.x) * 1.05) discard;
            c.rgb *= 0.92 + 0.12 * vnoise(wp.xz * 9.0) + (g - 0.5) * 0.35 * clamp(1.5 - fw * 220.0, 0.0, 1.0);
        } else if (iuv.y < -3.5) c.rgb *= 0.80 + 0.40 * vnoise(vec2(atan(wp.z * 8.0, wp.x * 8.0) * 40.0 + wp.x * 30.0, wp.y * (iuv.y < -4.5 ? 26.0 : 60.0)));
        else if (iuv.y < -2.5) c.rgb *= 0.86 + 0.28 * vnoise(wp.xz * 90.0 + wp.y * 60.0);
    }
#endif
#ifndef PLANT
    if (kind == 1 && hair_tip(iuv * texs.xy, iw)) discard;
#endif
    vec3 L = sun.xyz;
    vec3 alb = to_lin(c.rgb), r;
#define suncol_rgb suncol.rgb
#define sky_rgb sky.rgb
#define bounce_rgb bounce.rgb
    float eyel = 1.0;
    {
        // ambient occlusion and shafts from the small picture: only from neighbours at the same depth
        float w = 1.0 / gl_FragCoord.w;
        vec2 suv = gl_FragCoord.xy / res.x, fr = fract(suv * res.y - 0.5);
        vec4 zz = textureGather(pre, suv, 3), bl = vec4((1.0 - fr.x) * fr.y, fr.x * fr.y, fr.x * (1.0 - fr.y), (1.0 - fr.x) * (1.0 - fr.y));
        if (max(max(zz.x, zz.y), max(zz.z, zz.w)) < w * 0.94 - 0.15) { c0 = vec4(c.rgb, c.a); return; }  // hidden by what is drawn later
        vec4 wt = (bl + 0.001) * exp(-abs(zz - w) * 12.0 / max(0.03 * w, 0.2));
        float ws = wt.x + wt.y + wt.z + wt.w;
        float ao = 1.0, shaft = 1.0;
        if (ws > 1e-4) ao = dot(textureGather(aot, suv, 0), wt) / ws;
        shaft = dot(textureGather(aot, suv, 1), bl);
        vec3 Ng = normalize(inrm.xyz), N = Ng;
        float rough = m0.z, shine = m0.w, cav = 1.0;
        if (kind == 2) {
            float fw = length(fwidth(wp.xz)) * 0.7;
            vec2 sl = sea(wp.xz, cam.w, fw);
            N = normalize(vec3(-sl.x, -1.0, -sl.y));
        } else if (m0.y > 0.0 && opt.z > 0.0 && f0.x != 0) {
            vec4 mt = texture(matt, iuv * texs.xy);
            // the frame of the texture on the surface, from how position and texture change on the screen
            vec3 dp1 = dFdx(wp), dp2 = dFdy(wp), p2 = cross(dp2, Ng), p1 = cross(Ng, dp1);
            vec2 du1 = dFdx(iuv), du2 = dFdy(iuv);
            vec3 T = p2 * du1.x + p1 * du2.x, B = p2 * du1.y + p1 * du2.y;
            float inv = inversesqrt(max(max(dot(T, T), dot(B, B)), 1e-20));
            vec2 s = (mt.xy * 2.0 - 1.0) * m0.y;
            N = normalize(Ng - (T * s.x + B * s.y) * inv);
            cav = clamp(1.0 + (mt.z - 0.5) * 0.9 * min(m0.y, 1.0), 0.55, 1.2);
            rough = clamp(rough + (0.6 - mt.w) * 0.35, 0.08, 1.0);
#ifdef FLOOR  // worn, oiled wood: every plank shines a little differently, dull spots where many feet went
            float gl = clamp((ibase.a - 0.4) * 10.0, 0.0, 1.0);
            rough = clamp(0.30 + 0.16 * gl + (0.62 - mt.w) * 0.30 + 0.16 * vnoise(wp.xz * 0.9 + gl * 7.0), 0.2, 0.9);
            shine = 1.7 * (1.0 - smoothstep(0.50, 0.55, ibase.a));  // 1: an edge without shine
#endif
        }
#ifndef PLANT
        // what a part of a figure is made of (remaster_figure.inc): 1 skin or cloth, 2 leather, 3 metal, 4 hair, 5 satin, 6 felt, 7 shoe or sock, 8 face; her other costumes (remaster_costume.inc): 9 skin or cotton, 10 skin or satin, 11 blond hair
        vec2 puv = iuv * texs.xy;
        int part = kind == 1 && iw < 0.975 ? int((iw - 0.52) * 25.0 + 0.5) : 0;
        float skin = 0.0, cloth = 0.0, hair = 0.0, metal = 0.0, leather = 0.0, uvk = 1.0, eye = 0.0, lips = 0.0;
        if (part > 0) {
            float hi = max(c.r, max(c.g, c.b)), sat = (hi - min(c.r, min(c.g, c.b))) / max(hi, 0.01);
            skin = smoothstep(0.10, 0.17, sat) * (1.0 - smoothstep(0.46, 0.60, sat)) * smoothstep(0.0, 0.04, c.r - c.g) * smoothstep(-0.01, 0.03, c.g - c.b) * smoothstep(0.30, 0.45, hi);
            if (part == 1 || part == 9 || part == 10) cloth = 1.0 - skin;
            else if (part == 4 || part == 11) hair = 1.0 - skin;
            else if (part == 8) {  // her face: the picture says where eyes and lips are, in every expression
                vec2 q = (puv - vec2(0.475, 0.425)) / vec2(0.235, 0.066);
                float lod = max(log2(float(textureSize(tx, 0).x) / 16.0), 0.0);
                eye = (1.0 - skin) * (1.0 - smoothstep(0.80, 1.0, dot(q, q))) * (1.0 - skinny(textureLod(tx, vec2(0.44, 0.43), lod).rgb));
                lips = smoothstep(0.14, 0.24, c.r - c.g) * (1.0 - smoothstep(0.20, 0.25, puv.x)) * smoothstep(0.65, 0.67, puv.y) * (1.0 - smoothstep(0.76, 0.79, puv.y));
                skin = max(skin, lips);
                float blush = smoothstep(0.145, 0.24, c.r - c.g) * (1.0 - lips) * skin * smoothstep(0.20, 0.32, puv.x) * smoothstep(0.46, 0.52, puv.y) * (1.0 - smoothstep(0.62, 0.70, puv.y));
                alb *= mix(vec3(1.0), vec3(1.0, 0.90, 0.89), blush);  // the painted blush stays visible in the sun
            }
            else {
                skin = 0.0;
                if (part == 2) leather = 1.0;
                else if (part == 3) metal = 1.0;
                else if (part == 7) { cloth = smoothstep(0.60, 0.75, hi) * (1.0 - smoothstep(0.12, 0.22, sat)); leather = 1.0 - cloth; }
                else cloth = 1.0;
            }
            // some of her triangles have one point of the picture everywhere: no direction can be read from it
            uvk = smoothstep(0.03, 0.25, length(fwidth(puv)) / max(length(fwidth(wp)), 1e-6));
            N = normalize(mix(Ng, N, uvk * (1.0 - (0.75 * skin + 0.4 * hair + metal))));
            cav = mix(cav, 1.0, 0.6 * skin);
            // The purple top: its folds are painted, gathered above the belt and in the middle. Bright is raised, dark lies deep.
            float top = part == 1 && opt.y >= 0.0 ? cloth * step(0.282, puv.x) * smoothstep(0.135, 0.150, puv.y) * (1.0 - smoothstep(0.298, 0.304, puv.y)) * smoothstep(0.25, 0.45, min(c.r, c.b) - c.g) : 0.0;
            if (top > 0.0) {
                float w = float(textureSize(tx, 0).x), l1 = max(log2(w / 170.0), 0.0), l2 = max(log2(w / 85.0), 0.0);
                vec2 g = vec2(0.0), a = vec2(0.0062, 0.0), b = vec2(0.0148, 0.0);
                g.x = (textureLod(tx, puv + a, l1).r - textureLod(tx, puv - a, l1).r) + 0.8 * (textureLod(tx, puv + b, l2).r - textureLod(tx, puv - b, l2).r);
                g.y = 0.35 * (textureLod(tx, puv + a.yx, l1).r - textureLod(tx, puv - a.yx, l1).r) * smoothstep(0.200, 0.215, puv.y) * (1.0 - smoothstep(0.280, 0.290, puv.y));
                N = bump(N, Ng, puv, vec2(clamp(g.x * 1.5, -0.7, 0.7), clamp(g.y, -0.4, 0.4)) * top * uvk);
                vec3 over = textureLod(tx, puv - vec2(0.0, 0.014), l1).rgb;  // the blouse lies on it, the belt holds it: a soft shadow along both
                cav *= 1.0 - top * (0.38 * smoothstep(0.35, 0.10, over.r - over.g) + 0.30 * smoothstep(0.272, 0.300, puv.y));
            }
            float silk = 0.0, knit = 0.0;
            if (part > 8 && uvk > 0.0 && texs.x > 0.0) {  // her other costumes: folds and seams are painted, bright is raised; the picture of a texture pack shows them finely
                float w = float(textureSize(tx, 0).x), st = 1.0 / 256.0;
                float l1 = max(log2(w * st * 0.8), 0.0), l2 = l1 + 1.0, vis = clamp(1.4 - length(fwidth(puv)) * 110.0, 0.0, 1.0);
                vec2 a = vec2(st * 0.9, 0.0), b = vec2(st * 2.2, 0.0), g;
                vec3 lw = vec3(0.3, 0.4, 0.3);
                g.x = dot(textureLod(tx, puv + a, l1).rgb - textureLod(tx, puv - a, l1).rgb, lw) + 0.8 * dot(textureLod(tx, puv + b, l2).rgb - textureLod(tx, puv - b, l2).rgb, lw);
                g.y = dot(textureLod(tx, puv + a.yx, l1).rgb - textureLod(tx, puv - a.yx, l1).rgb, lw) + 0.8 * dot(textureLod(tx, puv + b.yx, l2).rgb - textureLod(tx, puv - b.yx, l2).rgb, lw);
                float dark = 1.0 - smoothstep(0.15, 0.40, hi), k = cloth * (part == 10 ? 0.45 : 0.55 + 2.0 * dark) + hair * 0.4;  // black cloth shows its folds only faintly
                N = bump(N, Ng, puv, clamp(g * 1.1 * k, vec2(-0.55), vec2(0.55)) * uvk * vis);
                vec2 q = puv * 256.0, fq = fwidth(q);
                silk = part == 10 ? cloth : 0.0;
                float ka = cloth * clamp(1.5 - (fq.x + fq.y) * 2.6, 0.0, 1.0), an = (q.x + q.y) * 1.45 * 6.2832;  // the weave
                N = bump(N, Ng, puv, vec2(0.7) * cos(an) * 0.08 * ka * uvk);
                alb *= 1.0 + 0.03 * sin(an) * ka;
                float white = cloth * smoothstep(0.35, 0.65, hi) * (1.0 - smoothstep(0.15, 0.35, sat));
                alb = mix(alb, pow(alb, vec3(1.45)) * 0.88, white);  // white in full sun: its painted folds must not fade
            }
            if ((part == 1 || part == 7) && f0.x != 0 && uvk > 0.0 && texs.x > 0.0 && textureSize(tx, 0).x == textureSize(tx, 0).y) {
                vec2 q = puv * 256.0, fq = fwidth(q);
                silk = float(part == 1) * cloth * smoothstep(0.25, 0.45, min(c.r, c.b) - c.g);  // the dress: fine diagonal weave with a soft gloss
                knit = cloth * smoothstep(0.10, 0.04, abs(c.r - c.b)) * (q.x < 40.0 && q.y > 45.0 && q.y < 102.0 || q.x > 79.0 && q.x < 102.0 && q.y < 38.0 || q.x > 205.0 && q.y > 195.0 ? 1.0 : 0.0);  // the stockings: fine ribs along the leg
                float ka = silk * clamp(1.5 - (fq.x + fq.y) * 2.6, 0.0, 1.0), kf = q.x > 205.0 ? 0.52 : q.x < 40.0 ? 0.70 : 1.0, kb = knit * clamp(1.6 - length(vec2(dFdx(q.x), dFdy(q.x))) * 2.4 * kf, 0.0, 1.0), a = (q.x + q.y) * 1.45 * 6.2832, b = q.x * kf * 6.2832;
                N = bump(N, Ng, puv, (vec2(0.7) * cos(a) * 0.09 * ka + vec2(cos(b) * 0.14 * kb, 0.0)) * uvk);
                alb *= 1.0 + 0.035 * sin(a) * ka + 0.045 * sin(b) * kb;
                // where cloth lies on something it is darker right beside its edge: cuff on the arm, collar on the neck, belt on the skirt, upper skirt on the ruffle
                float under = 0.0;
                under = max(under, skin * step(q.x, 22.5) * step(q.y, 48.0) * smoothstep(13.0, 21.6, q.x) * 0.9);
                if (q.x > 104.0 && q.x < 168.0 && q.y < 33.0) under = max(under, skin * 0.75 * smoothstep(5.0, 0.0, (q.x < 134.8 ? (q.x - 105.2) * 0.81 - (q.y + 9.0) * 0.585 : (166.5 - q.x) * 0.79 - (q.y + 9.0) * 0.61)));
                if (q.x < 165.0) under = max(under, silk * max(0.55 * smoothstep(156.0, 148.0, q.y) * step(146.5, q.y), 0.60 * smoothstep(206.0, 197.0, q.y) * step(196.4, q.y)));
                ao *= 1.0 - 0.55 * under;
                alb *= mix(vec3(1.0), skin > 0.5 ? vec3(0.78, 0.66, 0.62) : vec3(0.72), under * 0.75);
                // blood shows where skin is thin: elbows, tips of the fingers, knuckles
                float red = smoothstep(9.0, 1.5, length((q - vec2(71.0, 13.0)) * vec2(1.0, 0.8)));
                if (q.x > 187.5 && q.x < 213.0 && q.y < 46.0) red = max(red, max(0.75 * smoothstep(17.0, 6.0, q.y), 0.65 * smoothstep(34.0, 43.0, q.y)));
                alb *= mix(vec3(1.0), vec3(1.0, 0.86, 0.83), red * skin);
            }
            if (eye > 0.0) {  // a ball of glass behind the painted lid, which throws a soft shadow
                vec3 dp1 = dFdx(wp), dp2 = dFdy(wp), p2 = cross(dp2, Ng), p1 = cross(Ng, dp1);
                vec2 du1 = dFdx(puv), du2 = dFdy(puv), q = (puv - vec2(0.475, 0.425)) / vec2(0.235, 0.066);
                float s = sign(dot(cross(dp1, dp2), Ng));
                vec3 T = normalize(p2 * du1.x + p1 * du2.x) * s, B = normalize(p2 * du1.y + p1 * du2.y) * s;
                N = normalize(mix(N, normalize(Ng + (T * q.x + B * q.y) * 0.45), eye));
                float lid = 0.0;
                for (int i = 1; i <= 4; i++) { vec3 t = texture(tx, puv - vec2(0.0, 0.0065 * float(i))).rgb; lid += 1.0 - smoothstep(0.05, 0.30, max(t.r, max(t.g, t.b))); }
                eyel = 1.0 - 0.10 * lid * eye;
            }
            float grain = (vnoise(puv * vec2(700.0)) - 0.5) * clamp(1.5 - length(fwidth(puv)) * 700.0, 0.0, 1.0);
            float base = skin * (0.52 - 0.20 * lips) + eye * 0.14 + cloth * (part == 5 ? 0.46 : part == 6 ? 0.95 : 0.80) + leather * (part == 7 ? 0.24 : 0.34 + 0.12 * grain) + hair * 0.55 + metal * 0.22;
            rough = clamp(base + (rough - 0.6) * (0.3 + 0.7 * cloth) * (1.0 - metal), 0.12, 1.0);
            rough = clamp(rough - 0.20 * silk - 0.08 * knit, 0.12, 1.0);
            shine = 0.30 * silk + skin * (0.75 + 0.55 * lips) + eye * 1.2 + cloth * (part == 5 ? 0.55 : 0.12) + leather * (part == 7 ? 1.5 : 1.15) + hair * 0.25;
        }
#endif
        alb *= eyel;
        float nl = dot(N, L), ng = dot(Ng, L), thr = m1.x;
#if defined PLANT && !defined FLOOR
        thr = ibase.a;
#endif
       
#ifdef FLOOR
        float sh = ng < -0.05 && thr == 0.0 && nl < 0.0 ? 0.0 : board_shadow(wp, Ng, w);
#else
        float sh = kind < 2 && ng < -0.05 && thr == 0.0 && nl < 0.0 ? 0.0 : sun_shadow(wp, Ng, kind == 1, iw > 0.82 && iw < 0.86 ? 0.11 : iw > 0.90 && iw < 0.94 ? 0.24 : 0.0);  // (0.92: the gown, whose deep folds would shade each other in the corners of the triangles) the shadow of her face on itself has the corners of the few triangles behind it: the soft light does that
#endif
#ifndef PLANT
        // Light in the skin reaches a little around the edge. There only what is farther off than her own body may take it away, else it ends in a hard line.
        if (LITE == 0 && skin > 0.0 && ng < 0.30 && ng > -0.30) sh = mix(sh, sun_shadow(wp, Ng, true, 0.45), skin * smoothstep(0.30, 0.0, ng));
#endif
        float dif = max(nl, 0.0) * smoothstep(-0.05, 0.08, ng), back = thr * max(-ng, 0.0) * 0.7;
        if (kind == 1) dif = max(nl, 0.0) * smoothstep(0.0, iw > 0.82 && iw < 0.86 ? 0.55 : 0.4, ng);  // dark before the shadow of the figure on itself begins
        vec3 H = normalize(L + V);
        vec3 R = reflect(-V, N);
        float nh = max(dot(N, H), 0.0);
        float nv = max(dot(N, V), 0.02), fr5 = pow(1.0 - max(dot(V, H), 0.0), 5.0), fe = pow(1.0 - nv, 5.0);
        float upw = 0.5 - 0.5 * N.y;
        vec3 amb = mix(bounce_rgb, sky_rgb, upw) * ao * mix(1.0, cav, 0.6);
#ifndef PLANT
        vec3 dif3 = vec3(dif), sh3 = vec3(sh);
        if (skin > 0.0) {  // light goes into skin and comes out red a little further on
            vec3 w = vec3(0.26, 0.13, 0.08);
            dif3 = mix(dif3, max((vec3(nl) + w) / (1.0 + w), 0.0) * smoothstep(-w - 0.02, vec3(0.34), vec3(ng)), skin);
            sh3 = mix(sh3, pow(vec3(sh), vec3(0.72, 1.0, 1.08)), skin);
        }
        vec3 E = amb + suncol_rgb * (dif3 * sh3 + back * sh);
#else
        vec3 E = amb + suncol_rgb * (dif + back) * sh;
#endif
        E += vec3(1.0, 0.95, 0.88) * m1.w * suncol.g * (1.0 - min(dif * sh, 1.0));  // people and the ball stay readable in the shade
#ifdef FLOOR
        E += suncol_rgb * dif * sh * 0.30;  // the open joints take light away
#endif
        if (kind == 0) {
            // the painted light of the scenery stays; what counts is the difference to a plain sunlit surface
            float refl = mix(max(ng, 0.0), 0.76, 0.7);
            vec3 E0 = mix(bounce_rgb, sky_rgb, 0.5 - 0.5 * Ng.y) + suncol_rgb * refl;
            r = alb * E / dot(E0, vec3(0.3, 0.6, 0.1)) * 1.55;
        } else if (kind == 3) r = alb * (0.35 + 0.65 * sh) * (m0.w > 0.0 ? 0.16 : 1.0);
        else if (kind == 2) {
            // Clear water: the game's colours with their gradient to the horizon, what lies below shines through, and on
            // top the surroundings upside down (rm_mirror.frag), bent by the waves.
            float near = 1.0 / (1.0 + w * 0.016), deep = vnoise(wp.xz * 0.12 + cam.w * 0.02) - 0.5;
            vec3 body = alb * vec3(0.40, 0.66, 0.72) * vec3(1.0 - 0.30 * deep, 1.0 - 0.18 * deep, 1.0 - 0.08 * deep) * (0.80 + 0.20 * sh);
            body *= 1.0 - 1.1 * dot(N.xz, normalize(L.xz)) * near * (0.5 + 0.5 * sh);  // light falls through the side of a wave that is turned away from the sun
            float F = clamp(0.07 + 0.93 * pow(1.0 - nv, 3.0), 0.0, 0.72);
            vec3 rd = normalize(vec3(R.x, min(R.y, -0.02), R.z)), m;
            if (bounce.w > 0.0) {
                float mw, dist;
                vec2 u0 = mirror_uv(wp, mw);
                vec4 g = textureGather(mir, u0, 3);  // the nearest: beside an edge the places in between do not exist
                dist = clamp((min(min(g.x, g.y), min(g.z, g.w)) - w) * length(cam.xyz - wp) / max(w, 0.1), 0.4, 6.0);  // how far the light has come
                vec3 q = wp + rd * dist;
                vec2 u = mirror_uv(vec3(q.x, 2.0 * sky.w - q.y, q.z), mw);
                float rad = min(0.0008 + 0.012 * dist / max(w, 1.0), 0.004);  // ripples too small to see soften it, more so up and down
                m = textureLod(mir, u, 0.0).rgb * 0.28;
                int nm = LITE != 0 ? 3 : 6;
                for (int i = 0; i < nm; i++) { float a = float(i) * 6.2832 / float(nm); m += textureLod(mir, u + vec2(cos(a) * 0.5, sin(a) * 1.2) * rad, 0.0).rgb * 0.72 / float(nm); }
            } else m = sky_col(rd);
            m = mix(m, m * normalize(alb + 0.02) * 1.7, 0.30);  // a breath of the colour of the water
            c.a = mix(c.a, 1.0, 0.30 * smoothstep(0.1, 0.4, c.a));  // deep water hides more of the ground, the beach stays clear
            r = mix(body * c.a, m, F);
            c.a = 1.0 - (1.0 - F) * (1.0 - c.a);
            r /= max(c.a, 0.01);
            r += suncol_rgb * min(pow(nh, 700.0) * 3.0, 2.5) * sh;
        } else r = alb * E * 1.12;
        if (kind < 2) {
            float f0s = 0.04 * shine;
            r += suncol_rgb * ggx(nh, nv, max(nl, 0.0) + 1e-3, rough) * (f0s + (1.0 - f0s) * fr5 * shine * 0.5) * max(nl, 0.0) * sh * 3.0 * cav;
#ifdef FLOOR
            r += sky_col(R) * mix(vec3(1.0), alb * 4.0, 0.6) * (0.02 + fe * 0.26 * (1.0 - rough)) * ao * cav * min(icol.g * 1.4, 1.0) * (0.3 + 0.7 * sh);  // wood keeps its colour, shadows their strength
#else
#ifndef PLANT
            if (leather + metal > 0.0) {  // what is polished shows the sky above and the wood below
                vec3 env = mix(sky_col(R), bounce_rgb * 1.6, smoothstep(-0.10, 0.22 + rough * 0.4, R.y));
                env = mix(env, mix(bounce_rgb * 1.6, sky_rgb * 1.3, 0.5 - 0.5 * R.y), rough * 0.8);
                r += env * leather * (f0s + shine * fe * 0.55 * (1.0 - rough)) * ao * cav;
                vec3 f = min(alb * mix(vec3(1.0), vec3(1.05, 0.72, 0.60), smoothstep(0.12, 0.30, (max(alb.r, alb.g) - alb.b) / max(alb.r, 0.01))), 1.0);  // gold or silver
                env = vec3(1.0, 0.97, 0.90) * (0.10 + 1.15 * smoothstep(-0.35, 0.75, dot(R, normalize(vec3(0.0, -1.0, 0.0) + L * 0.8)))) * (0.45 + 0.55 * sh);  // bright above and towards the sun, dark below
                f += (1.0 - f) * fr5;
                r = mix(r, r * 0.22 + env * f * 1.5 * ao + suncol_rgb * f * ggx(nh, nv, max(nl, 0.0) + 1e-3, rough) * max(nl, 0.0) * sh * 1.6, metal);
            }
            r += sky_col(R) * (f0s + shine * fe * 0.35 * (1.0 - rough * 0.7)) * ao * cav * (1.0 - leather - metal - 0.8 * eye);
            if (hair > 0.0) {  // the light runs along the strands: two bands across them, the second in the colour of the hair
                vec3 dp1 = dFdx(wp), dp2 = dFdy(wp);
                vec2 du1 = dFdx(puv), du2 = dFdy(puv);
                vec3 T = cross(dp2, Ng) * du1.y + cross(Ng, dp1) * du2.y;  // where the picture runs down fastest
                vec3 Tu = cross(Ng, cross(dp2, Ng) * du1.x + cross(Ng, dp1) * du2.x);  // along which its columns run: some triangles have only one row of it
                T += dot(T, Tu) < 0.0 ? -Tu : Tu;
                T *= sign(dot(cross(dp1, dp2), Ng)) / max(length(T), 1e-12);
                T = mix(vec3(0.0, 1.0, 0.0), T, uvk);
                T = normalize(T - Ng * dot(T, Ng) + vec3(1e-6));
                float st = vnoise(vec2(puv.x * 170.0, puv.y * 5.0)) - 0.5, far = clamp(1.4 - length(fwidth(puv)) * 170.0, 0.0, 1.0);
                st = st * far + (vnoise(vec2(puv.x * 38.0, puv.y * 3.0)) - 0.5) * 0.7;
                float a = dot(normalize(T + Ng * (0.10 + 0.22 * st)), H), b = dot(normalize(T - Ng * (0.16 - 0.30 * st)), H);
                float lit = smoothstep(-0.1, 0.5, ng) * sh * mix(0.25, 1.0, smoothstep(0.16, 0.42, max(c.r, max(c.g, c.b)))), s1 = pow(max(1.0 - a * a, 0.0), 90.0), s2 = pow(max(1.0 - b * b, 0.0), 18.0);
                r += hair * mix(suncol_rgb, vec3(suncol.g), 0.6) * lit * (s1 * 0.11 * (0.7 + st) + s2 * 0.9 * (alb + 0.010) * (0.8 + st));
                r += hair * sky_col(R) * pow(max(1.0 - dot(T, V) * dot(T, V), 0.0), 8.0) * fe * 0.10 * ao;
            }
            if (eye > 0.0) r += eye * mix(sky_col(R), bounce_rgb, smoothstep(-0.2, 0.2, R.y)) * 0.22 * fe * ao;  // the surroundings at the rim of the wet eye
            if (cloth > 0.0) r += cloth * alb * (amb + suncol_rgb * 0.35 * (0.2 + 0.8 * sh) * max(ng + 0.3, 0.0)) * pow(1.0 - nv, 2.5) * (part == 6 ? 1.0 : 0.5);  // fine fibres catch light at the rim
            if (kind == 1) r += alb * suncol_rgb * pow(1.0 - nv, 3.0) * 0.35 * (0.3 + 0.7 * sh) * (1.0 - leather - metal - 0.6 * hair - 0.3 * skin);
#else
            r += sky_col(R) * (f0s + shine * fe * 0.35 * (1.0 - rough * 0.7)) * ao * cav;
            if (kind == 1) r += alb * suncol_rgb * pow(1.0 - nv, 3.0) * 0.35 * (0.3 + 0.7 * sh);
#endif
#endif
        }
#ifndef PLANT
        if (skin > 0.0 || part == 8) {  // full sun must not bleach her skin: bright places come closer together, their colour stays
            float hi = max(r.r, max(r.g, r.b));
            r *= hi > 0.55 ? (0.55 + (hi - 0.55) / (1.0 + 1.6 * (part == 8 ? 1.0 : skin) * (hi - 0.55))) / hi : 1.0;
        }
#endif
        if (kind < 2 && opt.w > 0.0) {  // hazy air, bright where the sun reaches it
            float d = length(cam.xyz - wp), ph = 0.55 + 0.9 * pow(max(dot(-V, L), 0.0), 6.0), h = 1.0 - exp(-d * 0.0045 * sun.w);
            r = r * (1.0 - h * 0.12) + suncol_rgb * vec3(1.0, 0.9, 0.72) * h * 0.07 * ph * pow(shaft, 2.5);
        }
    }
    if (kind == 0 && fract(m0.x) > 0.2) r = mix(r, vec3(0.010, 0.20, 0.23), 1.0 - exp(-max(wp.y - sky.w, 0.0) * 0.55));  // posts fade away in the deep
    c.rgb = kind >= 2 ? min(pow(r, vec3(1.0 / 2.2)), 1.0) : grade(r);
    if (f1.x != 0) c.rgb = mix(fogc.rgb, c.rgb, clamp(fog, 0.0, 1.0));
    if ((f2.w & 2) != 0) {
        float hi = max(c.r, max(c.g, c.b)), lo = min(c.r, min(c.g, c.b)), m = dot(c.rgb, vec3(0.2126, 0.7152, 0.0722));
        float k = clamp((m - 0.65) / 0.35, 0.0, 1.0) * clamp(1.0 - 2.0 * (hi - lo) / max(hi, 0.001), 0.0, 1.0);
        c.rgb *= 1.0 + vp.z * k * k;
    }
    int sm = int(vp.w + 0.5);
    float a = c.a;
    if (sm == 1) c.rgb *= clamp(2.0 * a, 0.0, 1.0); else if (sm == 2) c.rgb *= clamp(1.0 - 2.0 * a, 0.0, 1.0); else if (sm == 3) c.rgb *= fixa.rgb;
    c0 = c;
#ifdef DUAL
    if (f2.z == 1) c1 = vec4(clamp(2.0 * a, 0.0, 1.0)); else if (f2.z == 2) c1 = vec4(clamp(1.0 - 2.0 * a, 0.0, 1.0));
#endif
}
