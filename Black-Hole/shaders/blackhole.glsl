#version 330 core
in vec2 v_uv;
out vec4 FragColor;

// Screen & Physics Uniforms
uniform vec2 u_resolution;
uniform float u_M;
uniform float u_a;
uniform float u_fov;
uniform float u_d;

// Precomputed Camera Metric Uniforms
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

// 6D State Vector packed into native GPU vector types for SIMD speed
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

// Geodesic equations of motion (replaces F)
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

// Helper for RK4 linear combination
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

// Initialize ray state and Carter constants (replaces init_ray)
void init_ray(float x, float y, out State Y0, out ConstantsOfMotion c) {
    float norm = sqrt(x * x + y * y + u_d * u_d);
    float nr = -u_d / norm;
    float ntheta = -y / norm;
    float nphi = x / norm;

    float sqrt_Sigma0 = sqrt(u_cam_Sigma0);
    float sqrt_A0 = sqrt(u_cam_A0);

    float omega0 = (2.0 * u_M * u_a * u_cam_r0) / u_cam_A0;
    c.Lz = (sqrt_A0 * u_cam_sin_t0 * nphi) / sqrt_Sigma0;
    c.E = sqrt((u_cam_Sigma0 * u_cam_Delta0) / u_cam_A0) - omega0 * c.Lz;

    float vtheta0 = sqrt_Sigma0 * ntheta;
    float polar_term = 0.0;
    if (abs(c.Lz) > 1e-7) {
        polar_term = (c.Lz * c.Lz) / u_cam_sin2_t0;
    }

    c.Q = (vtheta0 * vtheta0) + u_cam_cos2_t0 * (polar_term - u_a * u_a * c.E * c.E);

    float P0 = c.E * (u_cam_r0 * u_cam_r0 + u_a * u_a) - u_a * c.Lz;
    float Lz_aE = c.Lz - u_a * c.E;
    float K0 = c.Q + Lz_aE * Lz_aE;
    float R0 = P0 * P0 - u_cam_Delta0 * K0;

    float vr0 = sign(nr) * sqrt(max(0.0, R0));

    Y0.pos = vec4(0.0, u_cam_r0, u_cam_theta0, 0.0);
    Y0.vel = vec2(vr0, vtheta0);
}

// Main ray integration loop (replaces trace_ray)
vec3 trace_ray(State Y0, ConstantsOfMotion c) {
    State Y = Y0;

    float r_horizon = u_M + sqrt(u_M * u_M - u_a * u_a);
    float r_disk_in = 3.8 * u_M;
    float r_disk_out = 13.5 * u_M;
    float r_escape = 30.0 * u_M;

    float h = 0.015; // Slightly larger base step for smooth iGPU framerate
    int max_steps = 2500;

    for (int i = 0; i < max_steps; i++) {
        float prev_r = Y.pos.y;
        float prev_theta = Y.pos.z;

        float step = h * max(prev_r / 10.0, 0.15);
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

        // 1. Event Horizon hit
        if (r <= r_horizon * 1.02) {
            return vec3(0.0, 0.0, 0.0);
        }

        // 2. Equatorial plane crossing (Accretion Disk)
        if ((prev_theta - HALF_PI) * (theta - HALF_PI) <= 0.0) {
            float d1 = abs(prev_theta - HALF_PI);
            float d2 = abs(theta - HALF_PI);
            float t_cross = d1 / (d1 + d2 + 1e-7);
            float r_cross = prev_r + t_cross * (r - prev_r);

            if (r_disk_in <= r_cross && r_cross <= r_disk_out) {
                float rings = 0.6 + 0.4 * sin(r_cross * 3.5) * cos(r_cross * 1.2);
                float intensity = (1.0 - (r_cross - r_disk_in) / (r_disk_out - r_disk_in)) * rings;
                return vec3(1.0, 0.4 + 0.6 * intensity, 0.1 * intensity);
            }
        }

        // 3. Escape to infinity (Celestial sphere checkerboard)
        if (r > r_escape) {
            float phi = Y.pos.w;
            // Use mod() instead of % in GLSL
            float grid = mod(floor(theta * 10.0) + floor(phi * 10.0), 2.0);
            if (abs(grid) < 0.5) {
                return vec3(0.05, 0.05, 0.15);
            } else {
                return vec3(0.1, 0.1, 0.25);
            }
        }
    }

    return vec3(0.0, 0.0, 0.0);
}

void main() {
    float aspect_ratio = u_resolution.x / u_resolution.y;
    
    // Match Python coordinate mapping: v_uv.y is 0 at bottom, 1 at top
    float x = (v_uv.x - 0.5) * u_fov * aspect_ratio;
    float y = (v_uv.y - 0.5) * u_fov + 1e-6;

    State Y0;
    ConstantsOfMotion c;
    init_ray(x, y, Y0, c);

    vec3 color = trace_ray(Y0, c);
    FragColor = vec4(clamp(color, 0.0, 1.0), 1.0);
}

