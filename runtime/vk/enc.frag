#version 450
precision highp float;
layout(std140, set = 0, binding = 0) uniform QB { vec4 qp, cg0, cg1, cg2; };
layout(set = 0, binding = 1) uniform sampler2D tx;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 o;
vec3 enc(vec3 x) { return clamp(mix(0.8 + (x - 1.0) / 15.0, x * 0.8, vec3(lessThanEqual(x, vec3(1.0)))), 0.0, 1.0); }
void main() {  // a picture for the frame generation (qp.x 1: HDR, light above white squeezed into 0..1)
    vec3 c = max(texelFetch(tx, ivec2(gl_FragCoord.xy), 0).rgb, 0.0);
    o = vec4(qp.x > 0.5 ? enc(c) : c, 1.0);
}
