#pragma once

#include "../platform/Platform.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

// Write your cross-platform rendering / simulation logic here.
// Works identically on Linux, macOS, Windows, and Android.
class App {
public:
    Shader shader;
    ScreenQuad quad;

    float offsetX = 0.0f;
    float offsetY = 0.0f;
    float zoom = 1.0f;
    int palette = 0;
    bool highDetail = true;

    App() : shader("shaders/vertex.glsl", "shaders/fragment.glsl") {
#ifndef __ANDROID__
        glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
#endif
    }

    ~App() {
        if (shader.ID) {
            glDeleteProgram(shader.ID);
        }
    }

    void onUpdate(float dt, const AppInput& input) {
        const float safeZoom = std::max(zoom, 0.1f);
        const float panSpeed = 1.2f / safeZoom;
        offsetX += input.moveRight * panSpeed * dt - (input.lookDeltaX * 0.0025f / safeZoom);
        offsetY += (input.moveForward + input.moveUp) * panSpeed * dt - (input.lookDeltaY * 0.0025f / safeZoom);

        if (input.zoomDelta != 0.0f) {
            zoom = std::clamp(zoom * std::exp(input.zoomDelta * 0.08f), 0.15f, 20.0f);
        }

        if (input.actionPressed) {
            highDetail = !highDetail;
            LOGI("Detail mode: %s", highDetail ? "HIGH" : "FAST");
        }

        if (input.altActionPressed) {
            palette = (palette + 1) % 3;
            LOGI("Palette: %d", palette);
        }

        if (input.reloadPressed) {
            if (shader.ID) glDeleteProgram(shader.ID);
            shader = Shader("shaders/vertex.glsl", "shaders/fragment.glsl");
            LOGI("Shaders reloaded.");
        }
    }

    void onRender(int width, int height, double timeSeconds) {
        if (width <= 0 || height <= 0) return;

        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, width, height);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        shader.use();
        shader.setVec2("u_resolution", static_cast<float>(width), static_cast<float>(height));
        shader.setFloat("u_time", static_cast<float>(timeSeconds));
        shader.setVec2("u_offset", offsetX, offsetY);
        shader.setFloat("u_zoom", zoom);
        shader.setInt("u_palette", palette);
        shader.setBool("u_highDetail", highDetail);

        quad.draw();
    }

    void formatWindowTitle(char* buf, size_t bufSize, double fps, double frameMs, bool vsyncOn) const {
        const char* vsyncTag = vsyncOn ? "" : " | VSYNC OFF";
        if (fps > 0.0) {
            std::snprintf(buf, bufSize,
                          "CrossPlatformApp | %s | Palette %d | Zoom %.2fx%s | %.1f FPS (%.1f ms)",
                          highDetail ? "HIGH" : "FAST", palette, zoom, vsyncTag, fps, frameMs);
        } else {
            std::snprintf(buf, bufSize,
                          "CrossPlatformApp | %s | Palette %d | Zoom %.2fx%s",
                          highDetail ? "HIGH" : "FAST", palette, zoom, vsyncTag);
        }
    }
};
