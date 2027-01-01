// 1: in the sun. The farther away what throws the shadow, the softer its edge.
float sun_shadow(vec3 p, vec3 n, bool round, float own) {
    if (opt.x == 0.0) return 1.0;
    float ndl = max(dot(n, sun.xyz), 0.0);
    vec3 q = shadow_pos(p + n * (round ? 0.05 + 0.09 * (1.0 - ndl) : 0.025 + 0.05 * (1.0 - ndl)) + sun.xyz * (0.015 + m1.y + own));
    vec2 e = abs(q.xy - 0.5);
    float edge = smoothstep(0.5, 0.46, max(e.x, e.y));
    if (edge <= 0.0) return 1.0;
    float m = res.w / res.z, dsum = 0.0, cnt = 0.0;  // m: map per metre
    if (round) {  // figures are small: the same samples for every pixel, a turned pattern would show as dots
#ifdef PLANT
        const int ns = 7;
#else
        int ns = LITE != 0 ? 10 : 24;
#endif
        float s = 0.0;
        for (int i = 0; i < ns; i++) {
            float r = sqrt((float(i) + 0.5) / float(ns)) * 0.035, a = float(i) * 2.399963;
            s += texture(shc, vec3(q.xy + vec2(cos(a), sin(a)) * r * m, q.z));
        }
        return mix(1.0, smoothstep(0.0, 1.0, s / float(ns)), edge);
    }
    // How the depth of the surface itself changes across the map (per metre): without it the floor, which lies aslant
    // to the sun, would count as its own shadow and make the soft edges hard.
    vec2 sl = -vec2(dot(n, normalize(sx.xyz)), dot(n, normalize(sy.xyz))) / max(ndl, 0.2) * length(sz.xyz);
    // The same samples for every pixel, and enough of them: a pattern turned from pixel to pixel shows as grain on the wood.
    int nb = LITE != 0 ? 7 : 12;
    for (int i = 0; i < nb; i++) {
        float r = sqrt((float(i) + 0.5) / float(nb)) * 0.30, a = float(i) * 2.399963;
        vec2 o = vec2(cos(a), sin(a)) * r;
        vec4 z = textureGather(shz, q.xy + o * m, 0) - dot(sl, o), b = vec4(greaterThan(z, vec4(q.z)));
        dsum += dot(z, b); cnt += dot(b, vec4(1.0));
    }
    if (cnt == 0.0) return 1.0;
    if (cnt == float(nb * 4)) return 1.0 - edge;
    float gap = (dsum / cnt - q.z) * 120.0, rad = clamp(gap * 0.012, 0.018, 0.10), s = 0.0;
    int num = LITE != 0 ? (rad < 0.06 ? 8 : 16) : rad < 0.06 ? 12 : 32;
    for (int i = 0; i < num; i++) {
        float r = sqrt((float(i) + 0.5) / float(num)) * rad, a = float(i) * 2.399963;
        vec2 o = vec2(cos(a), sin(a)) * r;
        s += texture(shc, vec3(q.xy + o * m, q.z + dot(sl, o)));
    }
    return mix(1.0, s / float(num), edge);
}
