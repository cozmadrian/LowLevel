#version 300 es
precision highp float;
precision highp int;

out vec4 FragColor;

uniform vec2 u_resolution;
uniform float u_time;
uniform vec2 u_offset;
uniform float u_zoom;
uniform int u_palette;
uniform bool u_highDetail;

vec3 paletteColor(float t, int mode) {
    if (mode == 1) {
        return 0.5 + 0.5 * cos(6.28318 * (t + vec3(0.00, 0.15, 0.35)));
    }
    if (mode == 2) {
        return mix(vec3(0.04, 0.08, 0.16), vec3(0.98, 0.62, 0.22), smoothstep(-0.6, 0.9, sin(t * 6.28318)));
    }
    return 0.5 + 0.5 * cos(6.28318 * (vec3(1.0, 0.85, 0.70) * t + vec3(0.10, 0.35, 0.65)));
}

void main() {
    vec2 res = max(u_resolution, vec2(1.0));
    vec2 p = ((gl_FragCoord.xy - 0.5 * res) / res.y) / max(u_zoom, 0.05) + u_offset;

    float d = length(p);
    float angle = atan(p.y, p.x);

    float wave = 0.0;
    int octaves = u_highDetail ? 6 : 3;
    float freq = 3.0;
    for (int i = 0; i < 6; ++i) {
        if (i >= octaves) break;
        wave += sin(p.x * freq + u_time * 0.7 + float(i)) * cos(p.y * freq - u_time * 0.5) / float(i + 1);
        freq *= 1.7;
    }

    float rings = sin(d * 14.0 - u_time * 2.0 + wave * 2.5);
    float glow = exp(-d * 1.4) + 0.22 * smoothstep(0.55, 1.0, rings);
    vec3 col = paletteColor(0.25 * wave + 0.15 * d + 0.08 * sin(angle * 3.0 + u_time), u_palette) * glow;

    if (u_highDetail) {
        vec2 grid = abs(fract(p * 4.0 - 0.5) - 0.5) / max(fwidth(p * 4.0), vec2(1e-4));
        float line = 1.0 - min(min(grid.x, grid.y), 1.0);
        col += vec3(0.12, 0.16, 0.22) * line;
    }

    FragColor = vec4(clamp(col, 0.0, 1.0), 1.0);
}
