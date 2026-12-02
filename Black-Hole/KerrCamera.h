#pragma once
#include <cmath>
#include "Shaders.h"

class KerrCam {
public:
    float r0;
    float theta0_deg;
    float fov;
    float d;

    KerrCam(float startR = 20.0f, float startThetaDeg = 82.0f, float fovVal = 0.9f, float dVal = 1.0f)
        : r0(startR), theta0_deg(startThetaDeg), fov(fovVal), d(dVal) {}

    // Precompute metric terms on CPU and send them to the active shader
    void uploadUniforms(const Shader& shader, float a, float M) const {
        float theta0 = theta0_deg * (3.14159265f / 180.0f);
        float sin_t0 = std::sin(theta0);
        float cos_t0 = std::cos(theta0);
        float sin2_t0 = sin_t0 * sin_t0;
        float cos2_t0 = cos_t0 * cos_t0;

        float Sigma0 = r0 * r0 + a * a * cos2_t0;
        float Delta0 = r0 * r0 - 2.0f * M * r0 + a * a;
        float r2_a2 = r0 * r0 + a * a;
        float A0 = (r2_a2 * r2_a2) - a * a * Delta0 * sin2_t0;

        shader.setFloat("u_fov", fov);
        shader.setFloat("u_d", d);
        shader.setFloat("u_cam_r0", r0);
        shader.setFloat("u_cam_theta0", theta0);
        shader.setFloat("u_cam_sin_t0", sin_t0);
        shader.setFloat("u_cam_cos_t0", cos_t0);
        shader.setFloat("u_cam_sin2_t0", sin2_t0);
        shader.setFloat("u_cam_cos2_t0", cos2_t0);
        shader.setFloat("u_cam_Sigma0", Sigma0);
        shader.setFloat("u_cam_Delta0", Delta0);
        shader.setFloat("u_cam_A0", A0);
    }
};
