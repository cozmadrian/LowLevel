#version 330 core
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

// Physics & Precomputed Camera Metric Uniforms (sent from KerrCamer.h)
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

// 6D State Vector packed into native GPU vector types
struct State {
    vec4 pos; // x: t, y: r, z: theta, w: phi
    vec2 vel; // x: vr, y: vtheta
};

struct ConstantsOfMotion {
    float E;
    float Lz;
    float Q;
};

float Delta(float r, float a, float M) {
    return r * r - 2.0 * M * r + a * a;
}

// Geodesic equations of motion
State F(State Y, float a, float M, ConstantsOfMotion c) {
    float r = Y.pos.y;
    float theta = Y.pos.z;
    float vr = Y.vel.x;
    float vtheta = Y.vel.y;

    float sin_t = sin(theta);
    float cos_t = cos(theta);
    float sin2 = sin_t * sin_t;
    float r2_a2 = r * r + a * a;
    
    float delta = Delta(r, a, M);
    float P = c.E * r2_a2 - a * c.Lz;
    float Lz_aE = c.Lz - a * c.E;
    float K = c.Q + Lz_aE * Lz_aE;

    State dY;
    dY.pos.x = (r2_a2 * P) / delta - a * (a * c.E * sin2 - c.Lz); // dt_dtau
    dY.pos.y = vr;                                                // dr_dtau
    dY.pos.z = vtheta;                                            // dtheta_dtau
    dY.vel.x = 2.0 * c.E * r * P - (r - M) * K;                   // dvr_dtau

    if (abs(sin_t) > 1e-5) {
        dY.pos.w = (a * P) / delta - (a * c.E - c.Lz / sin2);                         // dphi_dtau
        dY.vel.y = cos_t * sin_t * ((c.Lz * c.Lz) / (sin2 * sin2) - a * a * c.E * c.E); // dvtheta_dtau
    } else {
        dY.pos.w = (a * P) / delta - a * c.E;
        dY.vel.y = -cos_t * sin_t * a * a * c.E * c.E;
    }

    return dY;
}

State addState(State a, State b, float scale) {
    State res;
    res.pos = a.pos + b.pos * scale;
    res.vel = a.vel + b.vel * scale;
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
    nextY.pos = Y.pos + h6 * (k1.pos + 2.0 * k2.pos + 2.0 * k3.pos + k4.pos);
    nextY.vel = Y.vel + h6 * (k1.vel + 2.0 * k2.vel + 2.0 * k3.vel + k4.vel);
    return nextY;
}

// Initialize ray state and Carter constants
void init_ray(float x, float y, out State Y0, out ConstantsOfMotion c) {
    // 1. Ray direction in camera's 3D orthonormal frame (Eq. A.8)
    vec3 rayCam = normalize(vec3(x, y, u_d));

    // 2. Transform ray direction into FIDO local orthonormal basis {e_r, e_theta, e_phi} (Eq. A.10)
    // Note: u_camUp already points toward -e_theta, so signs match Boyer-Lindquist basis directly
    vec3 nF = rayCam.x * u_camRight + rayCam.y * u_camUp + rayCam.z * u_camForward;
    
    float nr = nF.x;
    float ntheta = nF.y;
    float nphi = nF.z;

    float sqrt_Sigma0 = sqrt(u_cam_Sigma0);
    float sqrt_A0 = sqrt(u_cam_A0);

    // 3. Canonical momenta & Carter constants (Eqs. A.11 & A.12)
    float omega0 = (2.0 * u_M * u_a * u_cam_r0) / u_cam_A0;
    c.Lz = (sqrt_A0 * u_cam_sin_t0 * nphi) / sqrt_Sigma0;
    c.E = sqrt((u_cam_Sigma0 * u_cam_Delta0) / u_cam_A0) - omega0 * c.Lz;

    float vtheta0 = sqrt_Sigma0 * ntheta;
    float polar_term = (abs(c.Lz) > 1e-7) ? (c.Lz * c.Lz) / u_cam_sin2_t0 : 0.0;
    c.Q = (vtheta0 * vtheta0) + u_cam_cos2_t0 * (polar_term - u_a * u_a * c.E * c.E);

    float P0 = c.E * (u_cam_r0 * u_cam_r0 + u_a * u_a) - u_a * c.Lz;
    float Lz_aE = c.Lz - u_a * c.E;
    float K0 = c.Q + Lz_aE * Lz_aE;
    float R0 = P0 * P0 - u_cam_Delta0 * K0;

    float vr0 = sign(nr) * sqrt(max(0.0, R0));

    // Start integration at camera's current (r0, theta0, phi0)
    Y0.pos = vec4(0.0, u_cam_r0, u_cam_theta0, u_cam_phi0);
    Y0.vel = vec2(vr0, vtheta0);
}

// Stabilized ray integration loop for float32 GPU
// Stabilized & optimized ray integration loop for close-range camera
vec3 trace_ray(State Y0, ConstantsOfMotion c) {
    State Y = Y0;

    float r_horizon = u_M + sqrt(u_M * u_M - u_a * u_a);
    float r_disk_in = 3.8 * u_M;
    float r_disk_out = 13.5 * u_M;
    
    // Dynamic escape radius: no need to integrate far beyond the camera or disk
    float r_escape = max(22.0 * u_M, u_cam_r0 * 1.25);

    float h = u_highRes ? 0.008 : 0.015;
    int max_steps = u_highRes ? 2500 : 1200;

    for (int i = 0; i < max_steps; i++) {
        float prev_r = Y.pos.y;
        float prev_theta = Y.pos.z;

        // 1. Adaptive step: keep fine steps across the entire accretion disk, boost only after r_disk_out
        float dist_factor = max((prev_r - r_horizon) / 10.0, 0.06);
        float pole_factor = max(sin(prev_theta), 0.22);
        float escape_boost = (Y.vel.x > 0.0 && prev_r > r_disk_out) ? 2.5 : 1.0;
        
        float step = h * dist_factor * pole_factor * escape_boost;

        Y = step_rk4(Y, step, u_a, u_M, c);

        // Pole bounce handling
        if (Y.pos.z < 0.0) {
            Y.pos.z = -Y.pos.z;
            Y.pos.w += PI;
            Y.vel.y = -Y.vel.y;
        } else if (Y.pos.z > PI) {
            Y.pos.z = TWO_PI - Y.pos.z;
            Y.pos.w += PI;
            Y.vel.y = -Y.vel.y;
        }

        float r = Y.pos.y;
        float theta = Y.pos.z;

        // Safety check against NaN/Inf
        if (isnan(r) || isinf(r)) {
            return vec3(0.0);
        }

        // 2. Event Horizon & Trapped Photon Early-Exit
        // Any inward-moving photon (vr < 0) below 1.25 * r_horizon is doomed
        if (r <= r_horizon * 1.02) {
            return vec3(0.0);
        }

        // 3. Equatorial plane crossing (Accretion Disk with smooth anti-aliased edges)
        if (i > 0 && abs(r - prev_r) < 2.0 * u_M) {
            if ((prev_theta - HALF_PI) * (theta - HALF_PI) <= 0.0) {
                float d1 = abs(prev_theta - HALF_PI);
                float d2 = abs(theta - HALF_PI);
                float t_cross = d1 / (d1 + d2 + 1e-7);
                float r_cross = prev_r + t_cross * (r - prev_r);

                if (r_disk_in <= r_cross && r_cross <= r_disk_out) {
                    // Smooth fade-in at inner edge and smooth fade-out at outer edge
                    float inner_fade = smoothstep(r_disk_in, r_disk_in + 0.5 * u_M, r_cross);
                    float outer_fade = 1.0 - smoothstep(r_disk_out - 0.5 * u_M, r_disk_out, r_cross);
                    float edge_mask = inner_fade * outer_fade;

                    float rings = 0.6 + 0.4 * sin(r_cross * 3.5) * cos(r_cross * 1.2);
                    float radial_grad = 1.0 - (r_cross - r_disk_in) / (r_disk_out - r_disk_in);
                    float intensity = radial_grad * rings * edge_mask;

                    vec3 diskColor = vec3(1.0, 0.4 + 0.6 * intensity, 0.1 * intensity) * edge_mask;
                    
                    // Blend smoothly with the background sky at the outer rim
                    vec3 skyBg = vec3(0.05, 0.05, 0.15);
                    return mix(skyBg, diskColor, edge_mask);
                }
            }
        }

        // 4. Escape to infinity (Celestial sphere)
        if (r > r_escape) {
            float phi = Y.pos.w;
            float grid = mod(floor(theta * 10.0) + floor(phi * 10.0), 2.0);
            return (abs(grid) < 0.5) ? vec3(0.05, 0.05, 0.15) : vec3(0.1, 0.1, 0.25);
        }
    }

    return vec3(0.0);
}

void main() {
    // Centered normalized screen coordinates in [-0.5, 0.5]
    vec2 uv = (gl_FragCoord.xy / u_resolution) - 0.5;
    
    float x = uv.x * u_fov * u_aspect + 1e-4;
	float y = uv.y * u_fov + 1e-5;

    State Y0;
    ConstantsOfMotion c;
    init_ray(x, y, Y0, c);

    vec3 color = trace_ray(Y0, c);
    FragColor = vec4(clamp(color, 0.0, 1.0), 1.0);
}


