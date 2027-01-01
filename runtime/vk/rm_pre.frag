#version 450
#extension GL_GOOGLE_include_directive : require
#include "rm_tip.glsl"
layout(std140, set = 0, binding = 0) uniform CB { vec4 envc, fogc, fixa, texs, texr; ivec4 f0, f1, f2; vec4 vp; };
layout(set = 0, binding = 1) uniform sampler2D tx;
layout(location = 0) in vec2 iuv; layout(location = 1) in vec4 icol; layout(location = 3) in vec3 wp; layout(location = 4) in vec4 nrm;
layout(location = 0) out vec4 o;
void main() {
    if (f0.x != 0 && texture(tx, iuv * texs.xy).a * icol.a < 0.45) discard;
    if (hair_tip(iuv * texs.xy, nrm.w)) discard;
    o = vec4(normalize(nrm.xyz), 1.0 / gl_FragCoord.w);
}
