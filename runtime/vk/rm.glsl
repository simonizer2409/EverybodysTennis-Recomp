// Shared by the shaders of the remastered look (runtime/remaster.inc: RmFrame). World: metres, y points DOWN.
layout(constant_id = 0) const int LITE = 0;  // 1: phones, fewer samples
layout(std140, set = 1, binding = 0) uniform RM {
    vec4 sx, sy, sz;        // world -> shadow map (x, y: 0..1, z: 1 near the sun)
    vec4 cam;               // xyz, w: time in seconds
    vec4 ray0, rayx, rayy;  // world = cam + depth * (ray0 + x * rayx + y * rayy), x, y in PSP pixels
    vec4 px0, px1, px2;     // world -> clip (x, y in PSP pixels * w, w)
    vec4 sun;               // towards the sun, w: strength of the light shafts
    vec4 suncol, sky, bounce;  // sky.w: height of the water, bounce.w: 1 when there is a mirror picture
    vec4 res;               // size of the picture, size of the small pictures, texel of the shadow map in metres, 1 / its size
    vec4 opt;               // switches for comparing: shadows, occlusion, surface maps, shafts
    vec4 pz;                // world -> depth * w
};
layout(set = 1, binding = 1) uniform sampler2D shz;
layout(set = 1, binding = 2) uniform sampler2DShadow shc;
layout(set = 1, binding = 3) uniform sampler2D aot;
layout(set = 1, binding = 4) uniform sampler2D pre;
layout(set = 1, binding = 5) uniform sampler2D matt;
layout(set = 1, binding = 6) uniform sampler2D mir;  // what the water mirrors, distance in alpha
layout(set = 1, binding = 7) uniform sampler2D sst;  // shadow on the boards, their distance (rm_ss.frag)
#define MIR 0.92  // it shows a little more than the screen
vec3 shadow_pos(vec3 w) { vec4 p = vec4(w, 1.0); return vec3(dot(sx, p), dot(sy, p), dot(sz, p)); }
vec2 mirror_uv(vec3 m, out float w) {  // m: a place already turned upside down
    vec4 q = vec4(m, 1.0);
    w = dot(px2, q);
    return ((vec2(dot(px0, q), dot(px1, q)) / max(w, 0.05) - vec2(240.0, 136.0)) * MIR + 256.0) / 512.0;
}
vec4 mirror_pos(vec3 p) {
    vec4 q = vec4(p.x, 2.0 * sky.w - p.y, p.z, 1.0);
    float w = dot(px2, q);
    return vec4((dot(px0, q) - 240.0 * w) * MIR / 256.0, (dot(px1, q) - 136.0 * w) * MIR / 256.0, dot(pz, q), w);
}
float ign(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }
float hash21(vec2 p) { p = fract(p * vec2(123.34, 456.21)); p += dot(p, p + 45.32); return fract(p.x * p.y); }
float vnoise(vec2 p) {
    vec2 i = floor(p), f = p - i;
    f = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    return mix(mix(hash21(i), hash21(i + vec2(1, 0)), f.x), mix(hash21(i + vec2(0, 1)), hash21(i + vec2(1, 1)), f.x), f.y);
}
// the sky in direction d (linear light), for reflections; the visible sky is the one of the game
vec3 sky_col(vec3 d) {
    float h = clamp(-d.y, -0.2, 1.0), s = max(dot(d, sun.xyz), 0.0);
    vec3 c = mix(vec3(0.22, 0.58, 0.88), vec3(0.012, 0.095, 0.47), pow(max(h, 0.0), 0.5));
    c = mix(c, vec3(0.95, 0.74, 0.50), 0.30 * exp(-max(h, 0.0) * 13.0) * (0.35 + 0.65 * s));
    return c + suncol.rgb * (0.9 * pow(s, 900.0) * 8.0 + 0.10 * pow(s, 24.0));
}
vec3 to_lin(vec3 c) { return pow(max(c, 0.0), vec3(2.2)); }
// bright colours roll off, then the colour mood: warm light, cooler shadows, a little more contrast
vec3 grade(vec3 c) {
    vec3 k = max(c - 0.6, 0.0);
    c = min(c, 0.6) + 0.4 * k / (k + 0.4);
    c = pow(c, vec3(1.0 / 2.2));
    c = mix(c, c * c * (3.0 - 2.0 * c), 0.42);
    float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
    c = mix(vec3(l), c, 1.14);
    return clamp(c + mix(vec3(-0.010, 0.000, 0.014), vec3(0.018, 0.006, -0.018), smoothstep(0.15, 0.75, l)), 0.0, 1.0);
}
