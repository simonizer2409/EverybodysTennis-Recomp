#version 450
precision highp float;
layout(std140, set = 0, binding = 0) uniform QB { vec4 qp, cg0, cg1, cg2; };
layout(set = 0, binding = 1) uniform sampler2D tx;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 o;
void main() {  // blurred along one direction (qp.y)
    vec3 s = textureLod(tx, uv, 0.0).rgb * 0.2;
    vec2 d = (qp.y > 0.0 ? vec2(1.0, 0.0) : vec2(0.0, 1.0)) / vec2(textureSize(tx, 0));
    for (int k = 1; k <= 5; k++) {
        float w = 0.4 / (1.0 + 0.5 * float(k)) * 0.5;
        s += (textureLod(tx, uv + d * float(k) * 1.5, 0.0).rgb + textureLod(tx, uv - d * float(k) * 1.5, 0.0).rgb) * w;
    }
    o = vec4(s * 0.8, 1.0);
}
