#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#endif

#ifdef __ANDROID__
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <android/asset_manager.h>
#include <android/log.h>
#include <android_native_app_glue.h>
#include <ctime>
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "BlackHole", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "BlackHole", __VA_ARGS__)
#else
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <filesystem>
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "Shaders.h"
#include "ScreenQuad.h"
#include "KerrCamera.h"

#define STB_IMAGE_IMPLEMENTATION
#include <stb/stb_image.h>

#ifdef _WIN32
// Prefer discrete NVIDIA / AMD GPU on Windows systems with hybrid graphics
extern "C" {
    __declspec(dllexport) unsigned long NvOptimusEnablement = 0x00000001;
    __declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

using namespace std;

// Global flags and simulation state
bool isHighRes = false;
bool alwaysHighRes = false;
bool vsyncEnabled = true;
bool reloadShaderRequested = false;
bool toggleSkyRequested = false;
int activeSkyIndex = 0;

const char* SKYBOX_DIRS[2] = {
    "assets/skybox_milkyway",
    "assets/skybox_starmap"
};

// Interactive preview state (drops to Low Res while moving or resizing unless alwaysHighRes)
double lastInteractionTime = 0.0;
bool wasHighResBeforeInteraction = false;

int currentTile = 0;
const int TOTAL_TILES = 12;
float M = 1.5f;
float a = 0.6f;
KerrCam camera(20.0f, 82.0f);

double getAppTimeSeconds() {
#ifdef __ANDROID__
    static double startSeconds = -1.0;
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    double now = static_cast<double>(ts.tv_sec) + static_cast<double>(ts.tv_nsec) * 1e-9;
    if (startSeconds < 0.0) {
        startSeconds = now;
    }
    return now - startSeconds;
#else
    return glfwGetTime();
#endif
}

// Temporarily switch to Low Res during movement or window resizing
void triggerInteractivePreview() {
    if (alwaysHighRes) {
        return;
    }
    currentTile = 0;
    if (isHighRes) {
        wasHighResBeforeInteraction = true;
        isHighRes = false;
    }
    lastInteractionTime = getAppTimeSeconds();
}

static unsigned char* loadImageAsset(const char* path, int* width, int* height, int* channels) {
#ifdef __ANDROID__
    if (g_androidAssetManager != nullptr) {
        AAsset* asset = AAssetManager_open(g_androidAssetManager, path, AASSET_MODE_BUFFER);
        if (!asset) {
            LOGE("Failed to open image asset: %s", path);
            return nullptr;
        }
        off_t len = AAsset_getLength(asset);
        std::vector<unsigned char> buffer(static_cast<size_t>(len));
        if (len > 0) {
            AAsset_read(asset, buffer.data(), static_cast<size_t>(len));
        }
        AAsset_close(asset);
        return stbi_load_from_memory(buffer.data(), static_cast<int>(len), width, height, channels, 4);
    }
    return nullptr;
#else
    return stbi_load(path, width, height, channels, 4);
#endif
}

static bool loadSkyCubemap(unsigned int cubemapTex, const std::string& folder) {
    static const char* FACE_NAMES[6] = {
        "px.jpg", "nx.jpg", "py.jpg", "ny.jpg", "pz.jpg", "nz.jpg"
    };

    glBindTexture(GL_TEXTURE_CUBE_MAP, cubemapTex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    bool allOk = true;
    int faceW = 0, faceH = 0;
    for (int i = 0; i < 6; ++i) {
        std::string path = folder + "/" + FACE_NAMES[i];
        int w = 0, h = 0, nrChannels = 0;
        unsigned char* data = loadImageAsset(path.c_str(), &w, &h, &nrChannels);
        if (data) {
            glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
            faceW = w;
            faceH = h;
            stbi_image_free(data);
        } else {
#ifdef __ANDROID__
            LOGE("ERROR: Failed to load cubemap face: %s", path.c_str());
#else
            cout << "ERROR: Failed to load cubemap face: " << path << endl;
#endif
            allOk = false;
        }
    }

    if (allOk) {
        glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
#ifdef __ANDROID__
        LOGI("Loaded skybox cubemap (%s): 6x %dx%d", folder.c_str(), faceW, faceH);
#else
        cout << "Loaded skybox cubemap (" << folder << "): 6x " << faceW << "x" << faceH << endl;
#endif
    }
    return allOk;
}

struct BlackHoleRenderer {
    Shader blackHoleShader;
    Shader blurShader;
    Shader postShader;
    ScreenQuad screenQuad;

    unsigned int skyTexture = 0;

    // HDR Scene FBOs (GL_RGBA16F preserves values > 1.0 for bloom)
    unsigned int fbo = 0;
    unsigned int lowResTexture = 0;
    unsigned int highResFbo = 0;
    unsigned int highResTexture = 0;
    unsigned int realtimeFbo = 0;
    unsigned int realtimeTexture = 0;

    // Quarter-resolution Ping-Pong FBOs for fast wide Gaussian Bloom
    unsigned int pingpongFBO[2] = {0, 0};
    unsigned int pingpongColorbuffers[2] = {0, 0};
    int bloomWidth = 0;
    int bloomHeight = 0;

    int lowWidth = 120;
    int lowHeight = 220;
    int highWidth = 800;
    int highHeight = 800;
    int rtWidth = 800;
    int rtHeight = 800;

    static void allocHDRTexture(unsigned int& tex, int w, int h, GLint filter) {
        if (!tex) glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R11F_G11F_B10F, w, h, 0, GL_RGB, GL_FLOAT, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }

    void resizeBloomBuffers(int winWidth, int winHeight) {
        int targetW = std::max(1, winWidth / 4);
        int targetH = std::max(1, winHeight / 4);
        if (targetW == bloomWidth && targetH == bloomHeight) return;

        bloomWidth = targetW;
        bloomHeight = targetH;
        for (int i = 0; i < 2; ++i) {
            if (!pingpongFBO[i]) glGenFramebuffers(1, &pingpongFBO[i]);
            glBindFramebuffer(GL_FRAMEBUFFER, pingpongFBO[i]);
            allocHDRTexture(pingpongColorbuffers[i], bloomWidth, bloomHeight, GL_LINEAR);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, pingpongColorbuffers[i], 0);
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    BlackHoleRenderer()
        : blackHoleShader("shaders/vertex.glsl", "shaders/blackhole.glsl"),
          blurShader("shaders/vertex.glsl", "shaders/blur.glsl"),
          postShader("shaders/vertex.glsl", "shaders/postprocess.glsl") {
#ifndef __ANDROID__
        glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
#endif
        glGenTextures(1, &skyTexture);
        loadSkyCubemap(skyTexture, SKYBOX_DIRS[activeSkyIndex]);

        // Low-res HDR FBO
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        allocHDRTexture(lowResTexture, lowWidth, lowHeight, GL_LINEAR);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, lowResTexture, 0);

        // Progressive High-res HDR FBO
        glGenFramebuffers(1, &highResFbo);
        glBindFramebuffer(GL_FRAMEBUFFER, highResFbo);
        allocHDRTexture(highResTexture, highWidth, highHeight, GL_LINEAR);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, highResTexture, 0);

        // Realtime High-res HDR FBO
        glGenFramebuffers(1, &realtimeFbo);
        glBindFramebuffer(GL_FRAMEBUFFER, realtimeFbo);
        allocHDRTexture(realtimeTexture, rtWidth, rtHeight, GL_LINEAR);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, realtimeTexture, 0);

        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        resizeBloomBuffers(800, 800);
    }

    ~BlackHoleRenderer() {
        if (fbo) glDeleteFramebuffers(1, &fbo);
        if (lowResTexture) glDeleteTextures(1, &lowResTexture);
        if (highResFbo) glDeleteFramebuffers(1, &highResFbo);
        if (highResTexture) glDeleteTextures(1, &highResTexture);
        if (realtimeFbo) glDeleteFramebuffers(1, &realtimeFbo);
        if (realtimeTexture) glDeleteTextures(1, &realtimeTexture);
        glDeleteFramebuffers(2, pingpongFBO);
        glDeleteTextures(2, pingpongColorbuffers);
        if (skyTexture) glDeleteTextures(1, &skyTexture);
        if (blackHoleShader.ID) glDeleteProgram(blackHoleShader.ID);
        if (blurShader.ID) glDeleteProgram(blurShader.ID);
        if (postShader.ID) glDeleteProgram(postShader.ID);
    }

    bool render(int winWidth, int winHeight, double currentTime) {
        if (winWidth <= 0 || winHeight <= 0) return false;

        bool restoredHighRes = false;
        if (!alwaysHighRes && wasHighResBeforeInteraction && (currentTime - lastInteractionTime) > 0.3) {
            isHighRes = true;
            wasHighResBeforeInteraction = false;
            restoredHighRes = true;
        }

        if (reloadShaderRequested) {
            if (blackHoleShader.ID) glDeleteProgram(blackHoleShader.ID);
            if (blurShader.ID) glDeleteProgram(blurShader.ID);
            if (postShader.ID) glDeleteProgram(postShader.ID);
            blackHoleShader = Shader("shaders/vertex.glsl", "shaders/blackhole.glsl");
            blurShader = Shader("shaders/vertex.glsl", "shaders/blur.glsl");
            postShader = Shader("shaders/vertex.glsl", "shaders/postprocess.glsl");
            reloadShaderRequested = false;
        }

        if (toggleSkyRequested) {
            loadSkyCubemap(skyTexture, SKYBOX_DIRS[activeSkyIndex]);
            toggleSkyRequested = false;
        }

        float aspect = static_cast<float>(winWidth) / static_cast<float>(winHeight);

        blackHoleShader.use();
        blackHoleShader.setFloat("u_time", static_cast<float>(currentTime));
        blackHoleShader.setFloat("u_aspect", aspect);
        blackHoleShader.setBool("u_highRes", alwaysHighRes || isHighRes);
        blackHoleShader.setFloat("u_M", M);
        blackHoleShader.setFloat("u_a", a);

        camera.uploadUniforms(blackHoleShader, a, M);

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_CUBE_MAP, skyTexture);
        blackHoleShader.setInt("u_skyCube", 0);

        unsigned int activeSceneTexture = 0;

        // 1. Render Black Hole into an offscreen HDR texture
        if (alwaysHighRes) {
            isHighRes = true;
            if (winWidth != rtWidth || winHeight != rtHeight) {
                rtWidth = winWidth;
                rtHeight = winHeight;
                allocHDRTexture(realtimeTexture, rtWidth, rtHeight, GL_LINEAR);
            }
            glBindFramebuffer(GL_FRAMEBUFFER, realtimeFbo);
            glViewport(0, 0, rtWidth, rtHeight);
            blackHoleShader.setVec2("u_resolution", static_cast<float>(rtWidth), static_cast<float>(rtHeight));
            screenQuad.draw();
            activeSceneTexture = realtimeTexture;
        } else if (isHighRes) {
            if (winWidth != highWidth || winHeight != highHeight) {
                highWidth = winWidth;
                highHeight = winHeight;
                allocHDRTexture(highResTexture, highWidth, highHeight, GL_LINEAR);
                currentTile = 0;
            }

            glBindFramebuffer(GL_FRAMEBUFFER, highResFbo);
            glViewport(0, 0, highWidth, highHeight);
            blackHoleShader.setVec2("u_resolution", static_cast<float>(highWidth), static_cast<float>(highHeight));

            if (currentTile < TOTAL_TILES) {
                int sliceHeight = (highHeight + TOTAL_TILES - 1) / TOTAL_TILES;
                int yStart = currentTile * sliceHeight;
                int actualHeight = std::min(sliceHeight, highHeight - yStart);

                if (actualHeight > 0) {
                    glEnable(GL_SCISSOR_TEST);
                    glScissor(0, yStart, highWidth, actualHeight);
                    screenQuad.draw();
                    glDisable(GL_SCISSOR_TEST);
                }
                currentTile++;
            }
            activeSceneTexture = highResTexture;
        } else {
            int targetLowWidth = std::max(1, static_cast<int>(lowHeight * aspect));
            if (targetLowWidth != lowWidth) {
                lowWidth = targetLowWidth;
                allocHDRTexture(lowResTexture, lowWidth, lowHeight, GL_LINEAR);
            }

            glBindFramebuffer(GL_FRAMEBUFFER, fbo);
            glViewport(0, 0, lowWidth, lowHeight);
            blackHoleShader.setVec2("u_resolution", static_cast<float>(lowWidth), static_cast<float>(lowHeight));
            screenQuad.draw();
            activeSceneTexture = lowResTexture;
        }

        // 2. Multi-pass Gaussian Bloom at quarter resolution (wide atmospheric glow)
        resizeBloomBuffers(winWidth, winHeight);
        glViewport(0, 0, bloomWidth, bloomHeight);

        blurShader.use();
        blurShader.setInt("u_image", 0);
        glActiveTexture(GL_TEXTURE0);

        bool horizontal = true;
        int blurPasses = 10; // 3 horizontal + 3 vertical passes for wide halo
        for (int i = 0; i < blurPasses; ++i) {
            glBindFramebuffer(GL_FRAMEBUFFER, pingpongFBO[horizontal ? 1 : 0]);
            blurShader.setBool("u_horizontal", horizontal);
            blurShader.setBool("u_extractBright", i == 0);
            glBindTexture(GL_TEXTURE_2D, (i == 0) ? activeSceneTexture : pingpongColorbuffers[horizontal ? 0 : 1]);
            screenQuad.draw();
            horizontal = !horizontal;
        }

        // 3. Final Composite Pass to Screen (HDR + Bloom + ACES + Color Grading)
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, winWidth, winHeight);

        postShader.use();
        postShader.setInt("u_sceneHDR", 0);
        postShader.setInt("u_bloomBlur", 1);
        postShader.setFloat("u_bloomStrength", 0.38f); // Adjust glow intensity here

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, activeSceneTexture);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, pingpongColorbuffers[horizontal ? 0 : 1]);

        screenQuad.draw();

        return restoredHighRes;
    }
};


#ifdef __ANDROID__

struct AndroidEngine {
    struct android_app* app = nullptr;
    EGLDisplay display = EGL_NO_DISPLAY;
    EGLSurface surface = EGL_NO_SURFACE;
    EGLContext context = EGL_NO_CONTEXT;
    int width = 0;
    int height = 0;
    bool animating = false;
    std::unique_ptr<BlackHoleRenderer> renderer;

    // Touch gesture state
    bool trackingSingle = false;
    bool trackingPinch = false;
    bool singleMovedPastSlop = false;
    float downX = 0.0f;
    float downY = 0.0f;
    double downTime = -1.0;
    float lastTouchX = 0.0f;
    float lastTouchY = 0.0f;
    float lastPinchDist = 0.0f;
    float lastMidX = 0.0f;
    float lastMidY = 0.0f;
    double lastTapTime = -1.0;
    float lastTapX = 0.0f;
    float lastTapY = 0.0f;
};

static int initDisplay(AndroidEngine* engine) {
    const EGLint attribs[] = {
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
        EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
        EGL_RED_SIZE, 8,
        EGL_GREEN_SIZE, 8,
        EGL_BLUE_SIZE, 8,
        EGL_ALPHA_SIZE, 8,
        EGL_NONE
    };

    EGLDisplay display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (display == EGL_NO_DISPLAY) {
        LOGE("eglGetDisplay failed");
        return -1;
    }
    if (!eglInitialize(display, nullptr, nullptr)) {
        LOGE("eglInitialize failed");
        return -1;
    }

    EGLConfig config;
    EGLint numConfigs = 0;
    if (!eglChooseConfig(display, attribs, &config, 1, &numConfigs) || numConfigs == 0) {
        LOGE("eglChooseConfig failed");
        return -1;
    }

    EGLSurface surface = eglCreateWindowSurface(display, config, engine->app->window, nullptr);
    if (surface == EGL_NO_SURFACE) {
        LOGE("eglCreateWindowSurface failed");
        return -1;
    }

    const EGLint ctxAttribs[] = {
        EGL_CONTEXT_CLIENT_VERSION, 3,
        EGL_NONE
    };
    EGLContext context = eglCreateContext(display, config, EGL_NO_CONTEXT, ctxAttribs);
    if (context == EGL_NO_CONTEXT) {
        LOGE("eglCreateContext failed");
        eglDestroySurface(display, surface);
        return -1;
    }

    if (!eglMakeCurrent(display, surface, surface, context)) {
        LOGE("eglMakeCurrent failed");
        eglDestroyContext(display, context);
        eglDestroySurface(display, surface);
        return -1;
    }

    eglQuerySurface(display, surface, EGL_WIDTH, &engine->width);
    eglQuerySurface(display, surface, EGL_HEIGHT, &engine->height);

    engine->display = display;
    engine->surface = surface;
    engine->context = context;
    engine->renderer = std::make_unique<BlackHoleRenderer>();
    engine->animating = true;

    LOGI("Android OpenGL ES 3.0 initialized (%dx%d)", engine->width, engine->height);
    return 0;
}

static void termDisplay(AndroidEngine* engine) {
    engine->animating = false;
    engine->renderer.reset();

    if (engine->display != EGL_NO_DISPLAY) {
        eglMakeCurrent(engine->display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (engine->context != EGL_NO_CONTEXT) {
            eglDestroyContext(engine->display, engine->context);
        }
        if (engine->surface != EGL_NO_SURFACE) {
            eglDestroySurface(engine->display, engine->surface);
        }
        eglTerminate(engine->display);
    }

    engine->display = EGL_NO_DISPLAY;
    engine->context = EGL_NO_CONTEXT;
    engine->surface = EGL_NO_SURFACE;
}

static void handleAppCmd(struct android_app* app, int32_t cmd) {
    auto* engine = static_cast<AndroidEngine*>(app->userData);
    switch (cmd) {
        case APP_CMD_INIT_WINDOW:
            if (engine->app->window != nullptr) {
                initDisplay(engine);
            }
            break;
        case APP_CMD_TERM_WINDOW:
            termDisplay(engine);
            break;
        case APP_CMD_GAINED_FOCUS:
            if (engine->display != EGL_NO_DISPLAY) {
                engine->animating = true;
            }
            break;
        case APP_CMD_LOST_FOCUS:
            engine->animating = false;
            break;
        case APP_CMD_WINDOW_RESIZED:
            if (engine->display != EGL_NO_DISPLAY && engine->surface != EGL_NO_SURFACE) {
                eglQuerySurface(engine->display, engine->surface, EGL_WIDTH, &engine->width);
                eglQuerySurface(engine->display, engine->surface, EGL_HEIGHT, &engine->height);
                triggerInteractivePreview();
            }
            break;
        default:
            break;
    }
}

static int32_t handleAndroidInput(struct android_app* app, AInputEvent* event) {
    auto* engine = static_cast<AndroidEngine*>(app->userData);
    int32_t eventType = AInputEvent_getType(event);

    if (eventType == AINPUT_EVENT_TYPE_MOTION) {
        int32_t action = AMotionEvent_getAction(event);
        int32_t actionMasked = action & AMOTION_EVENT_ACTION_MASK;
        size_t pointerCount = AMotionEvent_getPointerCount(event);

        if (actionMasked == AMOTION_EVENT_ACTION_DOWN) {
            float x = AMotionEvent_getX(event, 0);
            float y = AMotionEvent_getY(event, 0);
            engine->downX = x;
            engine->downY = y;
            engine->downTime = static_cast<double>(AMotionEvent_getEventTime(event)) * 1e-9;
            engine->singleMovedPastSlop = false;
            engine->lastTouchX = x;
            engine->lastTouchY = y;
            engine->trackingSingle = true;
            engine->trackingPinch = false;
            return 1;
        }

        if (actionMasked == AMOTION_EVENT_ACTION_POINTER_DOWN && pointerCount == 3) {
            activeSkyIndex = (activeSkyIndex + 1) % 2;
            toggleSkyRequested = true;
            currentTile = 0;
            engine->trackingPinch = false;
            engine->trackingSingle = false;
            engine->singleMovedPastSlop = true;
            engine->lastTapTime = -1.0;
            return 1;
        }

        if (actionMasked == AMOTION_EVENT_ACTION_POINTER_DOWN && pointerCount >= 2) {
            float x0 = AMotionEvent_getX(event, 0);
            float y0 = AMotionEvent_getY(event, 0);
            float x1 = AMotionEvent_getX(event, 1);
            float y1 = AMotionEvent_getY(event, 1);
            engine->lastPinchDist = std::hypot(x1 - x0, y1 - y0);
            engine->lastMidX = 0.5f * (x0 + x1);
            engine->lastMidY = 0.5f * (y0 + y1);
            engine->trackingPinch = true;
            engine->trackingSingle = false;
            engine->singleMovedPastSlop = true;
            engine->lastTapTime = -1.0;
            return 1;
        }

        if (actionMasked == AMOTION_EVENT_ACTION_MOVE) {
            if (pointerCount >= 2) {
                float x0 = AMotionEvent_getX(event, 0);
                float y0 = AMotionEvent_getY(event, 0);
                float x1 = AMotionEvent_getX(event, 1);
                float y1 = AMotionEvent_getY(event, 1);
                float dist = std::hypot(x1 - x0, y1 - y0);
                float midX = 0.5f * (x0 + x1);
                float midY = 0.5f * (y0 + y1);

                if (engine->trackingPinch) {
                    float distDelta = dist - engine->lastPinchDist;
                    camera.fov = std::clamp(camera.fov - distDelta * 0.0015f, 0.15f, 1.5f);

                    float midDx = midX - engine->lastMidX;
                    float midDy = midY - engine->lastMidY;
                    if (std::fabs(midDx) > 0.1f || std::fabs(midDy) > 0.1f) {
                        float distScale = std::clamp(camera.r0 / 12.0f, 0.20f, 1.0f);
                        camera.move3D(midDy * 0.02f * distScale, -midDx * 0.02f * distScale, 0.0f, 1.0f);
                    }
                    triggerInteractivePreview();
                }

                engine->lastPinchDist = dist;
                engine->lastMidX = midX;
                engine->lastMidY = midY;
                engine->trackingPinch = true;
                engine->trackingSingle = false;
                return 1;
            } else if (pointerCount == 1) {
                float x = AMotionEvent_getX(event, 0);
                float y = AMotionEvent_getY(event, 0);
                if (engine->trackingSingle) {
                    if (!engine->singleMovedPastSlop) {
                        float totalDist = std::hypot(x - engine->downX, y - engine->downY);
                        float slop = std::max(14.0f, 0.015f * static_cast<float>(std::min(engine->width, engine->height)));
                        if (totalDist > slop) {
                            engine->singleMovedPastSlop = true;
                            engine->lastTouchX = x;
                            engine->lastTouchY = y;
                        }
                    }
                    if (engine->singleMovedPastSlop) {
                        float dx = x - engine->lastTouchX;
                        float dy = engine->lastTouchY - y;
                        camera.processMouse(dx, dy, 0.004f);
                        triggerInteractivePreview();
                        engine->lastTouchX = x;
                        engine->lastTouchY = y;
                    }
                }
                engine->trackingSingle = true;
                engine->trackingPinch = false;
                return 1;
            }
        }

        if (actionMasked == AMOTION_EVENT_ACTION_POINTER_UP) {
            engine->trackingPinch = false;
            engine->trackingSingle = false;
            return 1;
        }

        if (actionMasked == AMOTION_EVENT_ACTION_UP) {
            float x = AMotionEvent_getX(event, 0);
            float y = AMotionEvent_getY(event, 0);
            double eventSec = static_cast<double>(AMotionEvent_getEventTime(event)) * 1e-9;
            if (engine->trackingSingle && !engine->singleMovedPastSlop && (eventSec - engine->downTime) < 0.30) {
                float tapRadius = std::max(120.0f, 0.12f * static_cast<float>(std::min(engine->width, engine->height)));
                float tapDx = x - engine->lastTapX;
                float tapDy = y - engine->lastTapY;
                if (engine->lastTapTime > 0.0 && (eventSec - engine->lastTapTime) < 0.45 &&
                    (tapDx * tapDx + tapDy * tapDy) <= (tapRadius * tapRadius)) {
                    // Toggle continuous ALWAYS HIGH-RES on double-tap
                    alwaysHighRes = !alwaysHighRes;
                    isHighRes = alwaysHighRes;
                    wasHighResBeforeInteraction = false;
                    currentTile = 0;
                    engine->lastTapTime = -1.0;
                    LOGI("Mode: %s", alwaysHighRes ? "ALWAYS HIGH RES" : "LOW RES");
                } else {
                    engine->lastTapTime = eventSec;
                    engine->lastTapX = x;
                    engine->lastTapY = y;
                }
            }
            engine->trackingSingle = false;
            engine->trackingPinch = false;
            return 1;
        }

        if (actionMasked == AMOTION_EVENT_ACTION_CANCEL) {
            engine->trackingSingle = false;
            engine->trackingPinch = false;
            return 1;
        }
    } else if (eventType == AINPUT_EVENT_TYPE_KEY) {
        int32_t keyCode = AKeyEvent_getKeyCode(event);
        int32_t keyAction = AKeyEvent_getAction(event);
        if (keyAction == AKEY_EVENT_ACTION_DOWN) {
            if (keyCode == AKEYCODE_VOLUME_UP) {
                a = std::min(0.998f, a + 0.04f);
                triggerInteractivePreview();
                return 1;
            }
            if (keyCode == AKEYCODE_VOLUME_DOWN) {
                a = std::max(0.0f, a - 0.04f);
                triggerInteractivePreview();
                return 1;
            }
        }
    }

    return 0;
}

void android_main(struct android_app* app) {
    AndroidEngine engine;
    engine.app = app;
    g_androidAssetManager = app->activity->assetManager;

    app->userData = &engine;
    app->onAppCmd = handleAppCmd;
    app->onInputEvent = handleAndroidInput;

    while (!app->destroyRequested) {
        int events = 0;
        struct android_poll_source* source = nullptr;
        int timeoutMs = engine.animating ? 0 : -1;

        while (ALooper_pollOnce(timeoutMs, nullptr, &events, reinterpret_cast<void**>(&source)) >= 0) {
            if (source != nullptr) {
                source->process(app, source);
            }
            if (app->destroyRequested) {
                termDisplay(&engine);
                return;
            }
            timeoutMs = 0;
        }

        if (engine.animating && engine.display != EGL_NO_DISPLAY && engine.surface != EGL_NO_SURFACE && engine.renderer) {
            eglQuerySurface(engine.display, engine.surface, EGL_WIDTH, &engine.width);
            eglQuerySurface(engine.display, engine.surface, EGL_HEIGHT, &engine.height);
            engine.renderer->render(engine.width, engine.height, getAppTimeSeconds());
            eglSwapBuffers(engine.display, engine.surface);
        }
    }

    termDisplay(&engine);
}

#else

// Desktop state (Linux / macOS / Windows)
bool mouseCaptured = false;
double lastMouseX = 400.0, lastMouseY = 400.0;
bool firstMouse = true;
double lastFrameTime = 0.0;

double currentFps = 0.0;
double currentFrameMs = 0.0;
int fpsFrameCount = 0;
double fpsSampleStart = 0.0;
double lastTitleUpdateTime = 0.0;

static void ensureWorkingDirectory(const char* argv0) {
    namespace fs = std::filesystem;
    std::error_code ec;
    auto hasAssets = [&](const fs::path& dir) -> bool {
        return fs::exists(dir / "shaders" / "blackhole.glsl", ec) &&
               fs::exists(dir / "assets" / "skybox_milkyway" / "px.jpg", ec);
    };

    if (hasAssets(fs::current_path(ec))) {
        return;
    }

    const fs::path relativeCandidates[] = {
        fs::path("Black-Hole"),
        fs::path(".."),
        fs::path("../.."),
        fs::path("../../Black-Hole")
    };
    for (const auto& candidate : relativeCandidates) {
        if (hasAssets(candidate)) {
            fs::current_path(candidate, ec);
            return;
        }
    }

    if (argv0 && argv0[0] != '\0') {
        fs::path exePath = fs::weakly_canonical(fs::path(argv0), ec);
        fs::path exeDir = exePath.parent_path();
        const fs::path exeCandidates[] = {
            exeDir,
            exeDir.parent_path(),
            exeDir.parent_path().parent_path(),
            exeDir.parent_path().parent_path() / "Black-Hole"
        };
        for (const auto& candidate : exeCandidates) {
            if (!candidate.empty() && hasAssets(candidate)) {
                fs::current_path(candidate, ec);
                return;
            }
        }
    }
}

static void printUsageAndControls(const char* exeName) {
    cout << "Usage: " << (exeName ? exeName : "Black_Hole") << " [options]\n"
         << "  --always-high-res, --highres   Keep full High-Res enabled continuously (no Low-Res drop)\n"
         << "  --no-vsync                     Disable V-Sync for uncapped GPU framerate measurement\n"
         << "  --help, -h                     Show this help\n\n"
         << "Controls:\n"
         << "  Left Click        Toggle mouse look capture\n"
         << "  Mouse Wheel       Adjust FOV (zoom)\n"
         << "  W/A/S/D           Move in 3D\n"
         << "  Space / Shift     Move up / down\n"
         << "  Up / Down         Adjust polar angle theta0\n"
         << "  Left / Right      Adjust black hole spin a\n"
         << "  F                 Toggle ALWAYS HIGH-RES (full frame every frame for GPU benchmark)\n"
         << "  H                 Toggle Progressive HIGH-RES (12-tile render when idle)\n"
         << "  V                 Toggle V-Sync ON / OFF\n"
         << "  T                 Switch skybox\n"
         << "  R                 Reload shaders from disk\n"
         << "  Esc               Quit\n" << endl;
}

void resetFpsCounter() {
    currentFps = 0.0;
    currentFrameMs = 0.0;
    fpsFrameCount = 0;
    fpsSampleStart = getAppTimeSeconds();
}

void updateWindowTitle(GLFWwindow* window) {
    float r_horizon = M + std::sqrt(std::max(0.0f, M * M - a * a));
    const char* zone = (camera.r0 <= r_horizon) ? " [INSIDE HORIZON]" : "";
    const char* resMode = alwaysHighRes ? "ALWAYS HIGH-RES" : (isHighRes ? "HIGH-RES" : "LOW-RES");
    const char* vsyncTag = vsyncEnabled ? "" : " | VSYNC OFF";
    char titleBuffer[256];
    if (currentFps > 0.0) {
        std::snprintf(titleBuffer, sizeof(titleBuffer),
                      "Kerr Black-Hole | a = %.3f | r0 = %.2f%s | %s%s | %.1f FPS (%.1f ms)",
                      a, camera.r0, zone, resMode, vsyncTag, currentFps, currentFrameMs);
    } else {
        std::snprintf(titleBuffer, sizeof(titleBuffer),
                      "Kerr Black-Hole | a = %.3f | r0 = %.2f%s | %s%s",
                      a, camera.r0, zone, resMode, vsyncTag);
    }
    glfwSetWindowTitle(window, titleBuffer);
    lastTitleUpdateTime = getAppTimeSeconds();
}

// Mouse click callback: Left-click toggles free mouse look
void mouse_button_callback(GLFWwindow* window, int button, int action, int mods) {
    (void)mods;
    if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS) {
        mouseCaptured = !mouseCaptured;
        firstMouse = true;
        glfwSetInputMode(window, GLFW_CURSOR, mouseCaptured ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
    }
}

// Mouse movement callback: rotates camera yaw & pitch
void cursor_pos_callback(GLFWwindow* window, double xpos, double ypos) {
    (void)window;
    if (!mouseCaptured) return;

    if (firstMouse) {
        lastMouseX = xpos;
        lastMouseY = ypos;
        firstMouse = false;
    }

    float xoffset = static_cast<float>(xpos - lastMouseX);
    float yoffset = static_cast<float>(lastMouseY - ypos);
    lastMouseX = xpos;
    lastMouseY = ypos;

    camera.processMouse(xoffset, yoffset);
    triggerInteractivePreview();
}

// Two-finger trackpad scroll / mouse wheel: smooth telephoto zoom (FOV)
void scroll_callback(GLFWwindow* window, double xoffset, double yoffset) {
    (void)window;
    (void)xoffset;
    camera.fov = std::clamp(camera.fov - static_cast<float>(yoffset) * 0.03f, 0.15f, 1.5f);
    triggerInteractivePreview();
}

// Smooth continuous 3D movement (called every frame inside while loop)
void processContinuousMovement(GLFWwindow* window, float deltaTime) {
    float forward = 0.0f, right = 0.0f, up = 0.0f;
    float distScale = std::clamp(camera.r0 / 12.0f, 0.20f, 1.0f);
    float moveSpeed = 10.0f * distScale * std::min(deltaTime, 0.05f);

    if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) forward += 1.0f;
    if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) forward -= 1.0f;
    if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) right   += 1.0f;
    if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) right   -= 1.0f;
    if (glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS)      up += 1.0f;
    if (glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS) up -= 1.0f;

    if (forward != 0.0f || right != 0.0f || up != 0.0f) {
        camera.move3D(forward, right, up, moveSpeed);
        if (getAppTimeSeconds() - lastTitleUpdateTime >= 0.10) {
            updateWindowTitle(window);
        }
        triggerInteractivePreview();
    }
}

void key_callback(GLFWwindow* window, int key, int scancode, int action, int mods) {
    (void)scancode;
    (void)mods;
    if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS)
        glfwSetWindowShouldClose(window, GLFW_TRUE);

    if (key == GLFW_KEY_F && action == GLFW_PRESS) {
        alwaysHighRes = !alwaysHighRes;
        isHighRes = alwaysHighRes;
        wasHighResBeforeInteraction = false;
        currentTile = 0;
        resetFpsCounter();
        cout << "Mode: " << (alwaysHighRes ? "ALWAYS HIGH RES (Realtime)" : "LOW RES (Interactive)") << endl;
        updateWindowTitle(window);
    }

    if (key == GLFW_KEY_H && action == GLFW_PRESS) {
        if (alwaysHighRes) {
            alwaysHighRes = false;
            isHighRes = true;
        } else {
            isHighRes = !isHighRes;
        }
        wasHighResBeforeInteraction = false;
        currentTile = 0;
        resetFpsCounter();
        cout << "Mode: " << (isHighRes ? "HIGH RES (Progressive)" : "LOW RES") << endl;
        updateWindowTitle(window);
    }

    if (key == GLFW_KEY_V && action == GLFW_PRESS) {
        vsyncEnabled = !vsyncEnabled;
        glfwSwapInterval(vsyncEnabled ? 1 : 0);
        resetFpsCounter();
        cout << "V-Sync: " << (vsyncEnabled ? "ON" : "OFF (Uncapped FPS)") << endl;
        updateWindowTitle(window);
    }

    if (key == GLFW_KEY_R && action == GLFW_PRESS) {
        reloadShaderRequested = true;
        cout << "Reloading shaders from disk..." << endl;
    }

    if (key == GLFW_KEY_T && action == GLFW_PRESS) {
        activeSkyIndex = (activeSkyIndex + 1) % 2;
        toggleSkyRequested = true;
        currentTile = 0;
    }

    if (action == GLFW_PRESS || action == GLFW_REPEAT) {
        bool moved = false;
        if (key == GLFW_KEY_UP)    { camera.theta0 = std::max(0.05f, camera.theta0 - 0.03f); moved = true; }
        if (key == GLFW_KEY_DOWN)  { camera.theta0 = std::min(3.09f, camera.theta0 + 0.03f); moved = true; }
        if (key == GLFW_KEY_RIGHT) { a = std::min(0.998f, a + 0.02f); moved = true; }
        if (key == GLFW_KEY_LEFT)  { a = std::max(0.0f, a - 0.02f); moved = true; }

        updateWindowTitle(window);

        if (moved) {
            triggerInteractivePreview();
        }
    }
}

void framebuffer_size_callback(GLFWwindow* window, int width, int height) {
    (void)window;
    if (width > 0 && height > 0) {
        glViewport(0, 0, width, height);
    }
    triggerInteractivePreview();
}

int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--always-high-res") == 0 ||
            std::strcmp(argv[i], "--highres") == 0 ||
            std::strcmp(argv[i], "--high-res") == 0) {
            alwaysHighRes = true;
            isHighRes = true;
        } else if (std::strcmp(argv[i], "--no-vsync") == 0) {
            vsyncEnabled = false;
        } else if (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0) {
            printUsageAndControls(argv[0]);
            return 0;
        }
    }

    ensureWorkingDirectory(argc > 0 ? argv[0] : nullptr);
    printUsageAndControls(argc > 0 ? argv[0] : nullptr);

    if (!glfwInit()) {
        cout << "Failed to initialize GLFW" << endl;
        return -1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif

    int initialWidth = 1920;
    int initialHeight = 1080;
    if (GLFWmonitor* primary = glfwGetPrimaryMonitor()) {
        int wx = 0, wy = 0, ww = 0, wh = 0;
        glfwGetMonitorWorkarea(primary, &wx, &wy, &ww, &wh);
        if (ww > 0 && wh > 0) {
            initialWidth = std::min(initialWidth, std::max(640, ww - 40));
            initialHeight = std::min(initialHeight, std::max(480, wh - 60));
        }
    }

    GLFWwindow* window = glfwCreateWindow(initialWidth, initialHeight, "Kerr Black-Hole", NULL, NULL);

    if (!window) {
        glfwTerminate();
        return -1;
    }

    glfwMakeContextCurrent(window);
    glfwSwapInterval(vsyncEnabled ? 1 : 0);
    glfwSetKeyCallback(window, key_callback);
    glfwSetMouseButtonCallback(window, mouse_button_callback);
    glfwSetCursorPosCallback(window, cursor_pos_callback);
    glfwSetScrollCallback(window, scroll_callback);
    glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        cout << "Failed to initialize GLAD" << endl;
        return -1;
    }
    updateWindowTitle(window);

    {
        BlackHoleRenderer renderer;
        lastFrameTime = getAppTimeSeconds();
        fpsSampleStart = lastFrameTime;

        while (!glfwWindowShouldClose(window)) {
            double currentTime = getAppTimeSeconds();
            float deltaTime = static_cast<float>(currentTime - lastFrameTime);
            lastFrameTime = currentTime;
            processContinuousMovement(window, deltaTime);

            int winWidth, winHeight;
            glfwGetFramebufferSize(window, &winWidth, &winHeight);

            if (winWidth <= 0 || winHeight <= 0) {
                glfwPollEvents();
                continue;
            }

            if (renderer.render(winWidth, winHeight, currentTime)) {
                updateWindowTitle(window);
            }

            glfwSwapBuffers(window);
            glfwPollEvents();

            fpsFrameCount++;
            double afterSwap = getAppTimeSeconds();
            double fpsElapsed = afterSwap - fpsSampleStart;
            if (fpsElapsed >= 0.25) {
                currentFps = fpsFrameCount / fpsElapsed;
                currentFrameMs = 1000.0 / std::max(currentFps, 1e-6);
                fpsFrameCount = 0;
                fpsSampleStart = afterSwap;
                updateWindowTitle(window);
            }
        }
    }

    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}

#endif
