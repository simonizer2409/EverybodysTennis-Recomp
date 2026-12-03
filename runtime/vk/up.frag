#version 450
precision highp float;
layout(std140, set = 0, binding = 0) uniform QB { vec4 qp, cg0, cg1; };
layout(set = 0, binding = 1) uniform sampler2D tx;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 o;
// colour settings on the way to the screen (cg0: brightness, contrast, saturation; cg1.x 1: on)
vec4 fin(vec4 c) {
    if (cg1.x < 0.5) return c;
    c.rgb = ((c.rgb - 0.5) * cg0.y + 0.5) * cg0.x;
    float l = dot(c.rgb, vec3(0.2126, 0.7152, 0.0722));
    c.rgb = clamp(mix(vec3(l), c.rgb, cg0.z), 0.0, 1.0);
    return c;
}
float cw(float x) { x = abs(x); return x < 1.0 ? (1.5 * x - 2.5) * x * x + 1.0 : x < 2.0 ? ((-0.5 * x + 2.5) * x - 4.0) * x + 2.0 : 0.0; }
void main() {  // bicubic, kept within the colours around it, then sharpened where the contrast is low to medium
    ivec2 sz = textureSize(tx, 0), hi = ivec2(sz.x * 480 / 512, sz.y * 272 / 512) - 1;
    vec2 p = uv * vec2(sz) - 0.5, b = floor(p), f = p - b;
    vec3 s = vec3(0.0), mn = vec3(1.0), mx = vec3(0.0), all = vec3(0.0);
    for (int j = -1; j <= 2; j++) for (int k = -1; k <= 2; k++) {
        vec3 q = texelFetch(tx, clamp(ivec2(b) + ivec2(k, j), ivec2(0), hi), 0).rgb;
        s += q * cw(float(k) - f.x) * cw(float(j) - f.y); all += q;
        if (j >= 0 && j <= 1 && k >= 0 && k <= 1) { mn = min(mn, q); mx = max(mx, q); }
    }
    vec3 c = clamp(s, mn, mx), d = mx - mn, amt = abs(qp.y) * clamp(1.0 - d, 0.0, 1.0);
    c = clamp(c + (c - all / 16.0) * amt, mn - d * 0.25, mx + d * 0.25);
    o = fin(vec4(max(c, 0.0), 1.0));
}
