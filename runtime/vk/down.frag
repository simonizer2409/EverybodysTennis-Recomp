#version 450
precision highp float;
layout(std140, set = 0, binding = 0) uniform QB { vec4 qp, cg0, cg1, cg2; };
layout(set = 0, binding = 1) uniform sampler2D tx;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 o;
void main() {
    int n = int(qp.y); ivec2 b = ivec2(gl_FragCoord.xy) * n; vec4 s = vec4(0.0);
    for (int j = 0; j < n; j++) for (int k = 0; k < n; k++) s += texelFetch(tx, b + ivec2(k, j), 0);
    o = s / float(n * n);
}
