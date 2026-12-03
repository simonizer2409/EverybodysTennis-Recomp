#version 450
precision highp float;
layout(std140, set = 0, binding = 0) uniform CB { vec4 envc, fogc, fixa, texs, texr; ivec4 f0, f1, f2; vec4 vp; };
layout(set = 0, binding = 1) uniform sampler2D tx;
layout(location = 0) in vec2 iuv; layout(location = 1) in vec4 icol; layout(location = 2) in float fog;
#ifdef DUAL
layout(location = 0, index = 0) out vec4 c0; layout(location = 0, index = 1) out vec4 c1;
#else
layout(location = 0) out vec4 c0;
#endif
bool cmpf(int f, int a, int b) {
    if (f == 0) return false; if (f == 1) return true; if (f == 2) return a == b; if (f == 3) return a != b;
    if (f == 4) return a < b; if (f == 5) return a <= b; if (f == 6) return a > b; return a >= b;
}
float cw(float x) { x = abs(x); return x < 1.0 ? (1.5 * x - 2.5) * x * x + 1.0 : x < 2.0 ? ((-0.5 * x + 2.5) * x - 4.0) * x + 2.0 : 0.0; }
vec4 sharp(vec2 uv, vec2 d) {  // text: bicubic, then steeper edges the larger a texel is on the screen
    vec2 p = uv - 0.5, b = floor(p), f = p - b;
    vec4 s = vec4(0.0), mx = s;
    ivec2 sz = textureSize(tx, 0);
    for (int j = -1; j <= 2; j++) for (int k = -1; k <= 2; k++) {
        vec4 q = texelFetch(tx, clamp(ivec2(b) + ivec2(k, j), ivec2(0), sz - 1), 0);
        mx = max(mx, q);
        s += q * cw(float(k) - f.x) * cw(float(j) - f.y);
    }
    s = clamp(s, 0.0, 1.0);
    float n = clamp(0.7 / max(max(d.x, d.y), 0.01), 1.0, 3.0), top = max(mx.a, 0.01);
    s.a = clamp((s.a / top - 0.58) * n + 0.58, 0.0, 1.0) * top;
    return s;
}
vec3 lim(vec3 x) { return (f2.w & 2) != 0 ? max(x, 0.0) : clamp(x, 0.0, 1.0); }
void main() {
    vec4 c = clamp(icol, 0.0, 1.0);
#ifdef DUAL
    c1 = vec4(0.0);
#endif
    if (f1.w != 0) { c0 = c; return; }
    if (f0.x != 0) {
        vec2 uv = iuv, d = fwidth(iuv);
        vec2 gx = dFdx(iuv) * texs.xy, gy = dFdy(iuv) * texs.xy;
        if (texr.x > 0.0) {  // texture inside a render target: wrap/clamp at the PSP texture size
            uv.x = texr.z > 0.5 ? clamp(uv.x, 0.5, texr.x - 0.5) : uv.x - floor(uv.x / texr.x) * texr.x;
            uv.y = texr.w > 0.5 ? clamp(uv.y, 0.5, texr.y - 0.5) : uv.y - floor(uv.y / texr.y) * texr.y;
        }
        vec4 t = (f2.w & 1) != 0 ? sharp(uv, d) : textureGrad(tx, (uv + texs.zw) * texs.xy, gx, gy);
        if (f0.z == 0) t.a = 1.0;
        int fn = f0.y;
        if (fn == 0) { c.rgb *= t.rgb; if (f0.z != 0) c.a *= t.a; }
        else if (fn == 1) { c.rgb = f0.z != 0 ? mix(c.rgb, t.rgb, t.a) : t.rgb; }
        else if (fn == 2) { c.rgb = mix(c.rgb, envc.rgb, t.rgb); if (f0.z != 0) c.a *= t.a; }
        else if (fn == 3) { c.rgb = t.rgb; if (f0.z != 0) c.a = t.a; }
        else { c.rgb = lim(c.rgb + t.rgb); if (f0.z != 0) c.a *= t.a; }
        if (f0.w != 0) c.rgb = lim(c.rgb * 2.0);
    }
    if (f1.x != 0) c.rgb = mix(fogc.rgb, c.rgb, clamp(fog, 0.0, 1.0));
    if (f1.y != 0) { int a = int(c.a * 255.0 + 0.5) & f2.y; if (!cmpf(f1.z, a, f2.x & f2.y)) discard; }
    // HDR: nearly white parts of the 3D picture get brighter; menus and displays (2D) do not
    if ((f2.w & 2) != 0) {
        float hi = max(c.r, max(c.g, c.b)), lo = min(c.r, min(c.g, c.b)), m = dot(c.rgb, vec3(0.2126, 0.7152, 0.0722));
        float k = clamp((m - 0.65) / 0.35, 0.0, 1.0) * clamp(1.0 - 2.0 * (hi - lo) / max(hi, 0.001), 0.0, 1.0);
        c.rgb *= 1.0 + vp.z * k * k;
    }
    // blend factors of the source are applied here (then the source factor is 1)
    int sm = int(vp.w + 0.5);
    float a = c.a;
    if (sm == 1) c.rgb *= clamp(2.0 * a, 0.0, 1.0); else if (sm == 2) c.rgb *= clamp(1.0 - 2.0 * a, 0.0, 1.0); else if (sm == 3) c.rgb *= fixa.rgb;
    c0 = c;
#ifdef DUAL
    if (f2.z == 1) c1 = vec4(clamp(2.0 * a, 0.0, 1.0)); else if (f2.z == 2) c1 = vec4(clamp(1.0 - 2.0 * a, 0.0, 1.0));
#endif
}
