// Last step on the way to the screen. cg0: brightness, contrast, saturation, glow;
// cg1.x 0 nothing, 1 normal, 2 HDR (linear, 1.0 = 80 nits; y white, z brightest, both / 80), 3 HDR10 (the same light as PQ);
// cg2: x stronger colours, y the picture comes from the frame generation (light above white squeezed into 0..1)
layout(set = 0, binding = 2) uniform sampler2D tg;
vec3 dec(vec3 x) { return mix(1.0 + (x - 0.8) * 15.0, x / 0.8, vec3(lessThanEqual(x, vec3(0.8)))); }
vec4 fin(vec4 c, vec2 at) {
    if (cg1.x < 0.5) return c;
    if (cg2.y > 0.5) c.rgb = dec(c.rgb);
    if (cg0.w > 0.0) c.rgb += textureLod(tg, at, 0.0).rgb * cg0.w;
    c.rgb = ((c.rgb - 0.5) * cg0.y + 0.5) * cg0.x;
    float l = dot(c.rgb, vec3(0.2126, 0.7152, 0.0722));
    c.rgb = mix(vec3(l), c.rgb, cg0.z);
    if (cg1.x < 1.5) { c.rgb = clamp(c.rgb, 0.0, 1.0); return c; }
    // HDR: gamma 2.2; light above white rolls off softly to the brightest the screen can show, the colour stays
    vec3 n = pow(max(c.rgb, 0.0), vec3(2.2));
    float t = max(n.r, max(n.g, n.b)), r = cg1.z / max(cg1.y, 0.001);
    if (r < 1.02) n = clamp(n, 0.0, 1.0);
    else if (t > 1.0) n *= (1.0 + (r - 1.0) * (1.0 - exp(-(t - 1.0) / (r - 1.0)))) / t;
    vec3 p = vec3(dot(n, vec3(1.2249, -0.2247, 0.0)), dot(n, vec3(-0.0420, 1.0419, 0.0)), dot(n, vec3(-0.0197, -0.0786, 1.0979)));
    c.rgb = mix(n, p, cg2.x) * cg1.y;
    if (cg1.x > 2.5) {  // Rec. 2020 colours, PQ curve
        vec3 b = vec3(dot(c.rgb, vec3(0.6274, 0.3293, 0.0433)), dot(c.rgb, vec3(0.0691, 0.9195, 0.0114)), dot(c.rgb, vec3(0.0164, 0.0880, 0.8956)));
        vec3 k = pow(clamp(b * 0.008, 0.0, 1.0), vec3(0.1593017578125));
        c.rgb = pow((0.8359375 + 18.8515625 * k) / (1.0 + 18.6875 * k), vec3(78.84375));
    }
    return c;
}
