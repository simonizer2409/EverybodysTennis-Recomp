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
float lum(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
void main() {
    ivec2 sz = textureSize(tx, 0), p = ivec2(gl_FragCoord.xy), hi = sz - 1; vec2 px = 1.0 / vec2(sz);
    vec3 c = texelFetch(tx, p, 0).rgb; float m = lum(c);
    float a = lum(texelFetch(tx, max(p + ivec2(-1, -1), ivec2(0)), 0).rgb), b = lum(texelFetch(tx, clamp(p + ivec2(1, -1), ivec2(0), hi), 0).rgb);
    float d = lum(texelFetch(tx, clamp(p + ivec2(-1, 1), ivec2(0), hi), 0).rgb), e = lum(texelFetch(tx, min(p + ivec2(1, 1), hi), 0).rgb);
    float lo = min(m, min(min(a, b), min(d, e))), up = max(m, max(max(a, b), max(d, e)));
    if (up - lo < max(0.04, up * 0.125)) { o = vec4(c, 1.0); return; }
    vec2 dir = vec2((d + e) - (a + b), (a + d) - (b + e));
    float r = max((a + b + d + e) * 0.03125, 0.0078125), s = 1.0 / (min(abs(dir.x), abs(dir.y)) + r);
    dir = clamp(dir * s, -8.0, 8.0) * px; vec2 t = gl_FragCoord.xy * px;
    vec3 n = 0.5 * (textureLod(tx, t - dir / 6.0, 0.0).rgb + textureLod(tx, t + dir / 6.0, 0.0).rgb);
    vec3 w = 0.5 * n + 0.25 * (textureLod(tx, t - dir * 0.5, 0.0).rgb + textureLod(tx, t + dir * 0.5, 0.0).rgb);
    float l = lum(w); o = vec4(l < lo || l > up ? n : w, 1.0);
}
