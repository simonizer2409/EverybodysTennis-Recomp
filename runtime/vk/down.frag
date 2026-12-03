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
void main() {
    int n = int(qp.y); ivec2 b = ivec2(gl_FragCoord.xy) * n; vec4 s = vec4(0.0);
    for (int j = 0; j < n; j++) for (int k = 0; k < n; k++) s += texelFetch(tx, b + ivec2(k, j), 0);
    o = s / float(n * n);
}
