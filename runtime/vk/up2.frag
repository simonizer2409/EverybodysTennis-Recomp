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
vec4 px4(ivec2 p) { ivec2 sz = textureSize(tx, 0); vec4 c = texelFetch(tx, clamp(p, ivec2(0), sz - 1), 0); c.rgb *= c.a; return c; }
float df(vec4 a, vec4 b) { return dot(abs(a - b), vec4(1.0, 1.5, 0.8, 1.5)); }
vec4 mixd(vec4 a, vec4 b, float da, float db) { float t = smoothstep(0.25, 0.75, clamp((da + 0.02) / (da + db + 0.04), 0.0, 1.0)); return mix(a, b, t); }
vec4 diag(ivec2 p) {
    vec4 a = px4(p), b = px4(p + ivec2(1, 0)), c = px4(p + ivec2(0, 1)), d = px4(p + ivec2(1, 1));
    vec4 n0 = px4(p + ivec2(-1, 0)), n1 = px4(p + ivec2(0, -1)), n2 = px4(p + ivec2(1, -1)), n3 = px4(p + ivec2(2, 0));
    vec4 n4 = px4(p + ivec2(2, 1)), n5 = px4(p + ivec2(1, 2)), n6 = px4(p + ivec2(0, 2)), n7 = px4(p + ivec2(-1, 1));
    float d1 = 3.0 * df(a, d) + df(n0, c) + df(n1, b) + df(b, n4) + df(c, n5);
    float d2 = 3.0 * df(b, c) + df(a, n7) + df(n3, d) + df(n2, a) + df(d, n6);
    return mixd((a + d) * 0.5, (b + c) * 0.5, d1, d2);
}
void main() {  // doubles a picture along its edges
    ivec2 q = ivec2(gl_FragCoord.xy), p = q >> 1, k = q & 1; vec4 r;
    if (k.x == 0 && k.y == 0) r = px4(p);
    else if (k.x == 1 && k.y == 1) r = diag(p);
    else { vec4 a = px4(p), b = px4(p + k), c = diag(p - k.yx), d = diag(p); r = mixd((a + b) * 0.5, (c + d) * 0.5, df(a, b), df(c, d)); }
    if (r.a > 0.0) r.rgb /= r.a;
    o = clamp(r, 0.0, 1.0);
}
