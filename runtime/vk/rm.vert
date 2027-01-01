#version 450
layout(std140, set = 0, binding = 0) uniform CB { vec4 envc, fogc, fixa, texs, texr; ivec4 f0, f1, f2; vec4 vp; };
layout(location = 0) in vec4 ip; layout(location = 1) in vec2 iuv; layout(location = 2) in vec4 ic; layout(location = 3) in float ifog;
layout(location = 4) in vec3 iw; layout(location = 5) in vec4 in_; layout(location = 6) in vec4 ib;
layout(location = 0) out vec2 uv; layout(location = 1) out vec4 col; layout(location = 2) out float fog;
layout(location = 3) out vec3 wp; layout(location = 4) out vec4 nrm; layout(location = 5) out vec4 base;
void main() {
    float W = 1.0 / max(ip.w, 1e-30);
    gl_Position = vec4((ip.x * vp.x - 1.0) * W, (ip.y * vp.y - 1.0) * W, clamp(ip.z, 0.0, 1.0) * W, W);
    uv = iuv; col = ic; fog = ifog; wp = iw; nrm = in_; base = ib;
}
