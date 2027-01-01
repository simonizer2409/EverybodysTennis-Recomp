// Amorette's hair: the tips are cut straight in the picture. Here they run out in small tufts of different length. p: place in the picture.
float tip_h(float x) { return fract(sin(x * 12.9898) * 43758.5453); }
float tip_n(float x) { float i = floor(x), f = fract(x); return mix(tip_h(i), tip_h(i + 1.0), f * f * (3.0 - 2.0 * f)); }
bool hair_tip(vec2 p, float nw) {
    float v = p.y * 128.0, u = p.x * 128.0;
    if (nw < 0.66 || nw > 0.70 || v < 112.0) return false;  // 4: hair
    float x = u / 3.1 + 0.5 * tip_n(u * 0.23), k = abs(fract(x) - 0.5) * 2.0;
    return v > 126.6 - 3.0 * tip_h(floor(x)) - 6.0 * pow(k, 1.5) - 1.6 * tip_n(u * 2.3);
}
