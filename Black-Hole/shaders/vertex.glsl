#version 300 es
precision highp float;

layout (location = 0) in vec2 a_pos; // Matches glVertexAttribPointer(0, ...) in ScreenQuad

out vec2 v_uv;

void main() {
    // Map [-1, 1] screen space to [0, 1] UV coordinates
    v_uv = a_pos * 0.5 + 0.5;
    gl_Position = vec4(a_pos, 0.0, 1.0);
}
