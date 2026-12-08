#version 300 es
precision highp float;

out vec4 FragColor;
in vec2 v_uv;

uniform sampler2D u_sceneHDR;
uniform sampler2D u_bloomBlur;
uniform float u_bloomStrength;

vec3 aces(vec3 x) {
    float a = 2.51;
    float b = 0.03;
    float c = 2.43;
    float d = 0.59;
    float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

void main() {
    vec3 hdrColor = texture(u_sceneHDR, v_uv).rgb;
    vec3 bloomColor = texture(u_bloomBlur, v_uv).rgb;

    // 1. Soft atmospheric glow (lower strength prevents harsh white blowout)
    vec3 combined = hdrColor + bloomColor * u_bloomStrength;

    // 2. ACES Filmic Tone Mapping
    vec3 mapped = aces(combined);

    // 3. Soften contrast & lift blacks into atmospheric midnight blue-grey
    vec3 coolShadows = vec3(0.032, 0.045, 0.062);
    mapped = mix(coolShadows, vec3(0.96, 0.95, 0.96), mapped);

    // Split-toning: cool IMAX blue in shadows, soft creamy-rose in highlights
    float luma = dot(mapped, vec3(0.2126, 0.7152, 0.0722));
    vec3 shadowTint = vec3(0.90, 0.96, 1.05);
    vec3 highlightTint = vec3(1.02, 0.98, 0.96);
    mapped *= mix(shadowTint, highlightTint, smoothstep(0.10, 0.80, luma));

    // 4. Gentle optical vignette
    vec2 vigUV = v_uv * (1.0 - v_uv.yx);
    float vig = pow(vigUV.x * vigUV.y * 15.0, 0.15);
    mapped *= vig;

    FragColor = vec4(mapped, 1.0);
}

