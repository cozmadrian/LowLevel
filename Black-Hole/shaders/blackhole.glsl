#version 300 es
precision highp float;
precision highp int;
precision highp samplerCube;

out vec4 FragColor;

// Screen & Render Uniforms (sent from main.cc)
uniform vec2 u_resolution;
uniform float u_time;
uniform float u_aspect;
uniform bool u_highRes;

uniform float u_cam_phi0;
uniform vec3 u_camForward; // (r_hat, theta_hat, phi_hat)
uniform vec3 u_camRight;
uniform vec3 u_camUp;

// Physics & Precomputed Camera Metric Uniforms (sent from KerrCamera.h)
uniform float u_M;
uniform float u_a;
uniform float u_fov;
uniform float u_d;
uniform float u_cam_r0;
uniform float u_cam_theta0;
uniform float u_cam_sin_t0;
uniform float u_cam_cos_t0;
uniform float u_cam_sin2_t0;
uniform float u_cam_cos2_t0;
uniform float u_cam_Sigma0;
uniform float u_cam_Delta0;
uniform float u_cam_A0;

const float PI = 3.14159265359;
const float HALF_PI = 1.57079632679;
const float TWO_PI = 6.28318530718;

uniform samplerCube u_skyCube;

// Singularity-free 8D State Vector: (r, vr) + unit sphere direction n + canonical tangent velocity w
struct State {
    vec2 rv; // x: r, y: vr
    vec3 n;  // Boyer-Lindquist unit vector (sin(theta)cos(phi), sin(theta)sin(phi), cos(theta))
    vec3 w;  // Canonical tangent velocity on S^2 (free of 1/sin^2(theta) pole singularity)
};

struct ConstantsOfMotion {
    float E;
    float Lz;
    float Q;
    float K;
};

float Delta(float r, float a, float M) {
    return r * r - 2.0 * M * r + a * a;
}

// Singularity-free geodesic equations of motion in Mino time
State F(State Y, float a, float M, ConstantsOfMotion c) {
    float r = Y.rv.x;
    float vr = Y.rv.y;
    float r2_a2 = r * r + a * a;

    float delta = Delta(r, a, M);
    float P = c.E * r2_a2 - a * c.Lz;
    float Omega_f = (a * P) / delta - a * c.E;

    float w2 = dot(Y.w, Y.w);
    float a2E2_nz = (a * a * c.E * c.E) * Y.n.z;

    vec3 zCrossN = vec3(-Y.n.y, Y.n.x, 0.0);
    vec3 zCrossW = vec3(-Y.w.y, Y.w.x, 0.0);

    State dY;
    dY.rv.x = vr;
    dY.rv.y = 2.0 * c.E * r * P - (r - M) * c.K;
    dY.n = Y.w + Omega_f * zCrossN;
    dY.w = -w2 * Y.n + Omega_f * zCrossW + a2E2_nz * (vec3(0.0, 0.0, 1.0) - Y.n.z * Y.n);
    return dY;
}

State addState(State a, State b, float scale) {
    State res;
    res.rv = a.rv + b.rv * scale;
    res.n  = a.n  + b.n  * scale;
    res.w  = a.w  + b.w  * scale;
    return res;
}

// 4th Order Runge-Kutta integrator
State step_rk4(State Y, float h, float a, float M, ConstantsOfMotion c) {
    float h2 = 0.5 * h;
    float h6 = h / 6.0;

    State k1 = F(Y, a, M, c);
    State k2 = F(addState(Y, k1, h2), a, M, c);
    State k3 = F(addState(Y, k2, h2), a, M, c);
    State k4 = F(addState(Y, k3, h),  a, M, c);

    State nextY;
    nextY.rv = Y.rv + h6 * (k1.rv + 2.0 * k2.rv + 2.0 * k3.rv + k4.rv);
    nextY.n  = Y.n  + h6 * (k1.n  + 2.0 * k2.n  + 2.0 * k3.n  + k4.n);
    nextY.w  = Y.w  + h6 * (k1.w  + 2.0 * k2.w  + 2.0 * k3.w  + k4.w);
    return nextY;
}

// Initialize ray state and Carter constants
void init_ray(float x, float y, out State Y0, out ConstantsOfMotion c) {
    vec3 rayCam = normalize(vec3(x, y, u_d));
    vec3 nF = rayCam.x * u_camRight + rayCam.y * u_camUp + rayCam.z * u_camForward;

    float nr = nF.x;
    float ntheta = nF.y;
    float nphi = nF.z;

    float sqrt_Sigma0 = sqrt(u_cam_Sigma0);
    float sqrt_A0 = sqrt(u_cam_A0);

    float omega0 = (2.0 * u_M * u_a * u_cam_r0) / u_cam_A0;
    c.Lz = (sqrt_A0 * u_cam_sin_t0 * nphi) / sqrt_Sigma0;
    c.E = sqrt((u_cam_Sigma0 * u_cam_Delta0) / u_cam_A0) - omega0 * c.Lz;

    float vtheta0 = sqrt_Sigma0 * ntheta;
    float polar_term = (abs(c.Lz) > 1e-7) ? (c.Lz * c.Lz) / u_cam_sin2_t0 : 0.0;
    c.Q = (vtheta0 * vtheta0) + u_cam_cos2_t0 * (polar_term - u_a * u_a * c.E * c.E);

    float P0 = c.E * (u_cam_r0 * u_cam_r0 + u_a * u_a) - u_a * c.Lz;
    float Lz_aE = c.Lz - u_a * c.E;
    c.K = c.Q + Lz_aE * Lz_aE;
    float R0 = P0 * P0 - u_cam_Delta0 * c.K;

    float vr0 = sign(nr) * sqrt(max(0.0, R0));

    float sin_p0 = sin(u_cam_phi0);
    float cos_p0 = cos(u_cam_phi0);
    vec3 e_r0     = vec3(u_cam_sin_t0 * cos_p0, u_cam_sin_t0 * sin_p0, u_cam_cos_t0);
    vec3 e_theta0 = vec3(u_cam_cos_t0 * cos_p0, u_cam_cos_t0 * sin_p0, -u_cam_sin_t0);
    vec3 e_phi0   = vec3(-sin_p0, cos_p0, 0.0);
    float w_phi0  = c.Lz / max(u_cam_sin_t0, 1e-4);

    Y0.rv = vec2(u_cam_r0, vr0);
    Y0.n  = e_r0;
    Y0.w  = vtheta0 * e_theta0 + w_phi0 * e_phi0;
}

// Stabilized geodesic ray integration with asymptotic 1/r Mino-time step bound
void trace_ray(State Y0, ConstantsOfMotion c,
               out bool escaped, out vec3 escapeDir,
               out vec3 accumColor, out float transmittance) {
    State Y = Y0;
    escaped = false;
    escapeDir = vec3(0.0, 0.0, 1.0);
    accumColor = vec3(0.0);
    transmittance = 1.0;

    float r_horizon = u_M + sqrt(max(0.0, u_M * u_M - u_a * u_a));
    float r_disk_in = 3.8 * u_M;
    float r_disk_out = 13.5 * u_M;

    // Asymptotic escape sphere well beyond camera & disk
    float r_escape = max(80.0 * u_M, u_cam_r0 * 4.0);

    float base_h  = u_highRes ? 0.010 : 0.018;
    float far_rel = u_highRes ? 0.035 : 0.060;
    int max_steps = u_highRes ? 2500 : 1200;
    float M_scale = max(u_M, 0.05);

    for (int i = 0; i < max_steps; i++) {
        State prevY = Y;
        float prev_r = Y.rv.x;

        // Bound Mino-time step by ~1/r at large r so dr/r stays bounded and RK4 stays stable
        float r_safe = max(prev_r, r_horizon + 0.05 * M_scale);
        float step_near = base_h * clamp((r_safe - r_horizon) / (5.0 * M_scale), 0.02, 1.0);
        float step_far  = far_rel / max(r_safe * max(abs(c.E), 0.1), 1.0);
        float step = min(step_near, step_far);

        Y = step_rk4(Y, step, u_a, u_M, c);

        // Keep n on unit sphere and w tangent to n
        Y.n = normalize(Y.n);
        Y.w -= dot(Y.n, Y.w) * Y.n;

        float r = Y.rv.x;

        // Safety check against NaN/Inf
        if (isnan(r) || isinf(r)) {
            break;
        }

        // Event Horizon capture
        if (r <= r_horizon * 1.02) {
            break;
        }

        // Equatorial plane crossing (n.z == 0) -> Accretion Disk
        if (i > 0 && abs(r - prev_r) < 2.0 * u_M) {
            if (prevY.n.z * Y.n.z <= 0.0) {
                float d1 = abs(prevY.n.z);
                float d2 = abs(Y.n.z);
                float t_cross = d1 / (d1 + d2 + 1e-7);
                float r_cross = mix(prev_r, r, t_cross);

                if (r_disk_in <= r_cross && r_cross <= r_disk_out) {
                    vec3 n_cross = normalize(mix(prevY.n, Y.n, t_cross));
                    float phi_cross = atan(n_cross.y, n_cross.x) - u_time * 0.15;

                    float sqrtM = sqrt(u_M);
                    float Omega = sqrtM / (pow(r_cross, 1.5) + u_a * sqrtM);

                    float inv_ut2 = 1.0 - (2.0 * u_M) / r_cross
                                  + (4.0 * u_a * u_M * Omega) / r_cross
                                  - (r_cross * r_cross + u_a * u_a + (2.0 * u_a * u_a * u_M) / r_cross) * Omega * Omega;
                    float ut = inversesqrt(max(inv_ut2, 1e-4));

                    float g = 1.0 / (ut * (1.0 - Omega * (c.Lz / max(c.E, 1e-5))));
                    g = clamp(g, 0.35, 2.2);

                    float beaming = pow(g, 3.0);

                    float inner_fade = smoothstep(r_disk_in, r_disk_in + 0.5 * u_M, r_cross);
                    float outer_fade = 1.0 - smoothstep(r_disk_out - 1.5 * u_M, r_disk_out, r_cross);
                    float edge_mask = inner_fade * outer_fade;

                    float rings = 0.65 + 0.35 * sin(r_cross * 3.5 + sin(phi_cross * 2.0) * 1.5);
                    float radial_grad = 1.0 - (r_cross - r_disk_in) / (r_disk_out - r_disk_in);
                    float baseIntensity = radial_grad * rings * edge_mask * beaming;

                    vec3 hotBlue  = vec3(0.75, 0.88, 1.0);
                    vec3 warmGold = vec3(1.0,  0.55, 0.15);
                    vec3 coolRed  = vec3(0.65, 0.12, 0.02);

                    vec3 baseColor = (g > 1.0)
                        ? mix(warmGold, hotBlue, clamp((g - 1.0) * 1.2, 0.0, 1.0))
                        : mix(coolRed, warmGold, clamp((g - 0.4) / 0.6, 0.0, 1.0));

                    vec3 diskColor = baseColor * baseIntensity * 1.4;

                    accumColor += transmittance * diskColor;
                    transmittance *= (1.0 - edge_mask);
                    if (transmittance < 0.01) {
                        break;
                    }
                }
            }
        }

        // Escape to asymptotic celestial sphere (interpolated to exact r_escape)
        if (r > r_escape) {
            if (r > prev_r) {
                float t_esc = clamp((r_escape - prev_r) / max(r - prev_r, 1e-6), 0.0, 1.0);
                Y.rv = mix(prevY.rv, Y.rv, t_esc);
                Y.n  = normalize(mix(prevY.n, Y.n, t_esc));
                Y.w  = mix(prevY.w, Y.w, t_esc);
                r = Y.rv.x;
            }

            float delta = Delta(r, u_a, u_M);
            float P = c.E * (r * r + u_a * u_a) - u_a * c.Lz;
            float Omega_f = (u_a * P) / delta - u_a * c.E;
            vec3 dn = Y.w + Omega_f * vec3(-Y.n.y, Y.n.x, 0.0);

            escapeDir = normalize(Y.rv.y * Y.n + r * dn);
            escaped = true;
            break;
        }
    }
}

void main() {
    // Centered normalized screen coordinates in [-0.5, 0.5]
    vec2 uv = (gl_FragCoord.xy / u_resolution) - 0.5;

    float x = uv.x * u_fov * u_aspect;
    float y = uv.y * u_fov;

    State Y0;
    ConstantsOfMotion c;
    init_ray(x, y, Y0, c);

    bool escaped = false;
    vec3 escapeDir = vec3(0.0, 0.0, 1.0);
    vec3 accumColor = vec3(0.0);
    float transmittance = 1.0;

    trace_ray(Y0, c, escaped, escapeDir, accumColor, transmittance);

    // Clamp mipmap gradient so strong Einstein lensing stays razor-sharp instead of blurring
    vec3 d = normalize(escapeDir);
    vec3 ddx = dFdx(d);
    vec3 ddy = dFdy(d);
    float maxGrad = 0.0018;
    float lenX = length(ddx);
    float lenY = length(ddy);
    if (!escaped) {
        ddx = vec3(0.0);
        ddy = vec3(0.0);
    } else {
        if (lenX > maxGrad) ddx *= (maxGrad / lenX);
        if (lenY > maxGrad) ddy *= (maxGrad / lenY);
    }

    vec3 color = accumColor;
    if (escaped) {
        vec3 sky = textureGrad(u_skyCube, d, ddx, ddy).rgb;
        sky = pow(max(sky, vec3(1e-6)), vec3(0.80)) * 1.15;
        color += transmittance * sky;
    }

    FragColor = vec4(clamp(color, 0.0, 1.0), 1.0);
}
