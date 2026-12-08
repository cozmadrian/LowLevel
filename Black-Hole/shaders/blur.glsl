#version 300 es
precision highp float;

out vec4 FragColor;
in vec2 v_uv;

uniform sampler2D u_image;
uniform bool u_horizontal;
uniform bool u_extractBright; // True only on the very first pass

// 9-tap Gaussian weights
const float weights[5] = float[](0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216);

vec3 samplePixel(vec2 uv) {
    vec3 col = texture(u_image, uv).rgb;
    if (u_extractBright) {
        // Gentle knee captures mid-bright plasma wisps as well as the core for a smoother halo
        float brightness = dot(col, vec3(0.2126, 0.7152, 0.0722));
        float knee = smoothstep(0.25, 2.4, brightness);
        return col * knee;
    }
    return col;
}

void main() {
    // 4.8x offset spreads the atmospheric glow softly across the frame
    vec2 texOffset = (1.0 / vec2(textureSize(u_image, 0))) * 4.8;
    vec3 result = samplePixel(v_uv) * weights[0];

    if (u_horizontal) {
        for (int i = 1; i < 5; ++i) {
            result += samplePixel(v_uv + vec2(texOffset.x * float(i), 0.0)) * weights[i];
            result += samplePixel(v_uv - vec2(texOffset.x * float(i), 0.0)) * weights[i];
        }
    } else {
        for (int i = 1; i < 5; ++i) {
            result += samplePixel(v_uv + vec2(0.0, texOffset.y * float(i))) * weights[i];
            result += samplePixel(v_uv - vec2(0.0, texOffset.y * float(i))) * weights[i];
        }
    }

    FragColor = vec4(result, 1.0);
}

