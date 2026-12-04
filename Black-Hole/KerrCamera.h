#pragma once
#include <cmath>
#include <algorithm>
#include "Shaders.h"

struct Vec3 {
    float x, y, z;
    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
};

inline Vec3 normalize(Vec3 v) {
    float len = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    return (len > 1e-6f) ? Vec3{v.x / len, v.y / len, v.z / len} : Vec3{0.0f, 0.0f, 1.0f};
}

inline Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

inline float dot(Vec3 a, Vec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

class KerrCam {
public:
    // Spherical Boyer-Lindquist coordinates of the camera
    float r0;
    float theta0; // In radians [0.05, PI - 0.05]
    float phi0;   // Azimuthal angle around the black hole

    // Camera orientation angles (controlled by mouse)
    float yaw;    // Horizontal look angle (radians)
    float pitch;  // Vertical look angle (radians)
    float fov;
    float d;

    KerrCam(float startR = 20.0f, float startThetaDeg = 82.0f, float fovVal = 0.71f, float dVal = 1.0f)
        : r0(startR), phi0(0.0f), yaw(0.0f), pitch(0.0f), fov(fovVal), d(dVal) {
        theta0 = startThetaDeg * (3.14159265f / 180.0f);
    }

    // Rotate camera view with mouse delta
    void processMouse(float xoffset, float yoffset, float sensitivity = 0.003f) {
        yaw += xoffset * sensitivity;
        pitch = std::clamp(pitch + yoffset * sensitivity, -1.5f, 1.5f);
    }

    // Move camera in 3D space along its current look/strafe vectors
    void move3D(float forwardInput, float rightInput, float upInput, float speed) {
        // Compute local FIDO basis in global 3D Cartesian space (Z is black hole spin axis)
        float st = std::sin(theta0), ct = std::cos(theta0);
        float sp = std::sin(phi0), cp = std::cos(phi0);

        Vec3 e_r     = {st * cp, st * sp, ct};
        Vec3 e_theta = {ct * cp, ct * sp, -st};
        Vec3 e_phi   = {-sp, cp, 0.0f};

        // Default camera looks inward (-e_r), right is (+e_phi), up is (-e_theta)
        Vec3 baseForward = e_r * -1.0f;
        Vec3 baseRight   = e_phi;
        Vec3 baseUp      = e_theta * -1.0f;

        // Apply Yaw (around baseUp) and Pitch (around local Right)
        Vec3 camForward = normalize(
            baseForward * (std::cos(yaw) * std::cos(pitch)) +
            baseRight   * (std::sin(yaw) * std::cos(pitch)) +
            baseUp      * std::sin(pitch)
        );
        Vec3 camRight = normalize(cross(camForward, baseUp));
        Vec3 camUp    = cross(camRight, camForward);

        // Current 3D Cartesian position
        Vec3 pos = e_r * r0;
        pos = pos + (camForward * forwardInput + camRight * rightInput + baseUp * upInput) * speed;

        // Convert updated 3D Cartesian position back to Boyer-Lindquist spherical coordinates
        float newR = std::sqrt(pos.x * pos.x + pos.y * pos.y + pos.z * pos.z);
        // Prevent a single movement step from crossing through r = 0 or going too close to the ring singularity
        if (newR < 1.2f || dot(pos, e_r) <= 0.0f) {
            Vec3 fallback = normalize((newR > 1e-6f && dot(pos, e_r) > 0.0f) ? pos : e_r);
            pos = fallback * 1.2f;
            newR = 1.2f;
        }
        r0 = std::clamp(newR, 1.2f, 80.0f);
        theta0 = std::clamp(std::acos(std::clamp(pos.z / std::max(newR, 1e-6f), -1.0f, 1.0f)), 0.05f, 3.09f);
        phi0 = std::atan2(pos.y, pos.x);
    }

    // Precompute metric terms and Appendix A.1 FIDO basis vectors on CPU
    void uploadUniforms(const Shader& shader, float a, float M) const {
        float sin_t0 = std::sin(theta0);
        float cos_t0 = std::cos(theta0);
        float sin2_t0 = sin_t0 * sin_t0;
        float cos2_t0 = cos_t0 * cos_t0;

        float Sigma0 = r0 * r0 + a * a * cos2_t0;
        float Delta0 = r0 * r0 - 2.0f * M * r0 + a * a;
        float r2_a2 = r0 * r0 + a * a;
        float A0 = (r2_a2 * r2_a2) - a * a * Delta0 * sin2_t0;

        // Build Camera orthonormal basis expressed in FIDO local frame (r_hat, theta_hat, phi_hat)
        // Base camera (yaw=0, pitch=0) looks toward the black hole: (-1, 0, 0) in FIDO frame
        Vec3 fidoForward = {-std::cos(yaw) * std::cos(pitch), -std::sin(pitch), std::sin(yaw) * std::cos(pitch)};
        Vec3 fidoWorldUp = {0.0f, -1.0f, 0.0f}; // -e_theta points "up" toward North Pole
        Vec3 fidoRight   = normalize(cross(fidoForward, fidoWorldUp));
        Vec3 fidoUp      = cross(fidoRight, fidoForward);

        shader.setFloat("u_fov", fov);
        shader.setFloat("u_d", d);
        shader.setFloat("u_cam_r0", r0);
        shader.setFloat("u_cam_theta0", theta0);
        shader.setFloat("u_cam_phi0", phi0);
        shader.setFloat("u_cam_sin_t0", sin_t0);
        shader.setFloat("u_cam_cos_t0", cos_t0);
        shader.setFloat("u_cam_sin2_t0", sin2_t0);
        shader.setFloat("u_cam_cos2_t0", cos2_t0);
        shader.setFloat("u_cam_Sigma0", Sigma0);
        shader.setFloat("u_cam_Delta0", Delta0);
        shader.setFloat("u_cam_A0", A0);

        // Send camera 3D orientation vectors in FIDO basis (r_hat, theta_hat, phi_hat)
        glUniform3f(glGetUniformLocation(shader.ID, "u_camForward"), fidoForward.x, fidoForward.y, fidoForward.z);
        glUniform3f(glGetUniformLocation(shader.ID, "u_camRight"),   fidoRight.x,   fidoRight.y,   fidoRight.z);
        glUniform3f(glGetUniformLocation(shader.ID, "u_camUp"),      fidoUp.x,      fidoUp.y,      fidoUp.z);
    }
};

