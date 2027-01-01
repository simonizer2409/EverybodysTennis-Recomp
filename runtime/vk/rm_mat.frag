#version 450
// Surface map of a texture: xy slope, z height against the surroundings, w smoothness. Light and dark of the
// texture count as high and low, at four sizes.
layout(set = 0, binding = 1) uniform sampler2D tx;
layout(push_constant) uniform PC { vec4 m0, m1; };  // m0: 1 / size of the map
layout(location = 0) out vec4 o;
vec2 uv; float mid;
float H(vec2 d, float l) { vec4 c = textureLod(tx, uv + d, l); return mix(mid, dot(c.rgb, vec3(0.3, 0.59, 0.11)), c.a); }
void main() {
    uv = gl_FragCoord.xy * m0.xy;
    vec4 c = textureLod(tx, uv, 0.0);
    mid = dot(c.rgb, vec3(0.3, 0.59, 0.11));
    vec2 g = vec2(0.0); float avg = 0.0;
    for (int i = 0; i < 4; i++) {
        float s = float(1 << i);
        vec2 e = m0.xy * s;
        float a = H(vec2(-e.x, -e.y), 0.0), b = H(vec2(0, -e.y), 0.0), d = H(vec2(e.x, -e.y), 0.0), f = H(vec2(-e.x, 0), 0.0),
              h = H(vec2(e.x, 0), 0.0), j = H(vec2(-e.x, e.y), 0.0), k = H(vec2(0, e.y), 0.0), l = H(vec2(e.x, e.y), 0.0);
        g += vec2(d + 2.0 * h + l - a - 2.0 * f - j, j + 2.0 * k + l - a - 2.0 * b - d) * (i == 0 ? 0.30 : i == 1 ? 0.28 : i == 2 ? 0.24 : 0.18);
        avg += (a + b + d + f + h + j + k + l) / 32.0;
    }
    o = vec4(clamp(g * 0.5 + 0.5, 0.0, 1.0), clamp((mid - avg) * 1.5 + 0.5, 0.0, 1.0), clamp(0.35 + 0.8 * mid, 0.0, 1.0));
}
