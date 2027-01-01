#version 450
layout(set = 0, binding = 1) uniform sampler2D tx;
layout(location = 0) in vec2 uv;
void main() { if (texture(tx, uv).a < 0.45) discard; }
