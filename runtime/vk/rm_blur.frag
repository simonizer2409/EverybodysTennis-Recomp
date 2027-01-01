#version 450
#extension GL_GOOGLE_include_directive : require
#include "rm.glsl"
layout(push_constant) uniform PC { vec4 m0, m1; };
layout(location = 0) out vec4 o;
void main() {
    ivec2 c = ivec2(gl_FragCoord.xy), hi = ivec2(res.y) - 1;
    float w = texelFetch(pre, c, 0).w;
    vec4 s = vec4(0.0); float t = 0.0;
    for (int i = -4; i <= 4; i++) {
        ivec2 q = clamp(c + ivec2(m0.xy) * i, ivec2(0), hi);
        float a = exp(-float(i * i) * 0.09) * exp(-abs(texelFetch(pre, q, 0).w - w) * 6.0 / max(w * 0.05, 0.5));
        s += a * texelFetch(aot, q, 0); t += a;
    }
    o = s / t;
}
