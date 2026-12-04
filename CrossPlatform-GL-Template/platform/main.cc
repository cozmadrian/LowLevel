#define STB_IMAGE_IMPLEMENTATION
#include "../src/App.h"

#include <cstring>
#include <filesystem>
#include <memory>

#ifdef _WIN32
// Prefer discrete NVIDIA / AMD GPU on Windows systems with hybrid graphics
extern "C" {
    __declspec(dllexport) unsigned long NvOptimusEnablement = 0x00000001;
    __declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

#ifdef __ANDROID__

struct AndroidEngine {
    struct android_app* app = nullptr;
    EGLDisplay display = EGL_NO_DISPLAY;
    EGLSurface surface = EGL_NO_SURFACE;
    EGLContext context = EGL_NO_CONTEXT;
    int width = 0;
    int height = 0;
    bool animating = false;
    double lastFrameTime = 0.0;
    std::unique_ptr<App> game;

    // Buffered frame inputs accumulated from touch events
    AppInput pendingInput;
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
    if (display == EGL_NO_DISPLAY || !eglInitialize(display, nullptr, nullptr)) {
        LOGE("EGL initialization failed");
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

    const EGLint ctxAttribs[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    EGLContext context = eglCreateContext(display, config, EGL_NO_CONTEXT, ctxAttribs);
    if (context == EGL_NO_CONTEXT || !eglMakeCurrent(display, surface, surface, context)) {
        LOGE("OpenGL ES 3.0 context creation failed");
        if (context != EGL_NO_CONTEXT) eglDestroyContext(display, context);
        eglDestroySurface(display, surface);
        return -1;
    }

    eglQuerySurface(display, surface, EGL_WIDTH, &engine->width);
    eglQuerySurface(display, surface, EGL_HEIGHT, &engine->height);

    engine->display = display;
    engine->surface = surface;
    engine->context = context;
    engine->game = std::make_unique<App>();
    engine->lastFrameTime = getTimeSeconds();
    engine->animating = true;

    LOGI("Android OpenGL ES 3.0 initialized (%dx%d)", engine->width, engine->height);
    return 0;
}

static void termDisplay(AndroidEngine* engine) {
    engine->animating = false;
    engine->game.reset();

    if (engine->display != EGL_NO_DISPLAY) {
        eglMakeCurrent(engine->display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (engine->context != EGL_NO_CONTEXT) eglDestroyContext(engine->display, engine->context);
        if (engine->surface != EGL_NO_SURFACE) eglDestroySurface(engine->display, engine->surface);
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
            if (engine->app->window != nullptr) initDisplay(engine);
            break;
        case APP_CMD_TERM_WINDOW:
            termDisplay(engine);
            break;
        case APP_CMD_GAINED_FOCUS:
            if (engine->display != EGL_NO_DISPLAY) engine->animating = true;
            break;
        case APP_CMD_LOST_FOCUS:
            engine->animating = false;
            break;
        case APP_CMD_WINDOW_RESIZED:
            if (engine->display != EGL_NO_DISPLAY && engine->surface != EGL_NO_SURFACE) {
                eglQuerySurface(engine->display, engine->surface, EGL_WIDTH, &engine->width);
                eglQuerySurface(engine->display, engine->surface, EGL_HEIGHT, &engine->height);
            }
            break;
        default:
            break;
    }
}

static int32_t handleAndroidInput(struct android_app* app, AInputEvent* event) {
    auto* engine = static_cast<AndroidEngine*>(app->userData);
    if (AInputEvent_getType(event) != AINPUT_EVENT_TYPE_MOTION) {
        return 0;
    }

    int32_t actionMasked = AMotionEvent_getAction(event) & AMOTION_EVENT_ACTION_MASK;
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
        engine->pendingInput.altActionPressed = true;
        engine->trackingPinch = false;
        engine->trackingSingle = false;
        engine->singleMovedPastSlop = true;
        engine->lastTapTime = -1.0;
        return 1;
    }

    if (actionMasked == AMOTION_EVENT_ACTION_POINTER_DOWN && pointerCount >= 2) {
        float x0 = AMotionEvent_getX(event, 0), y0 = AMotionEvent_getY(event, 0);
        float x1 = AMotionEvent_getX(event, 1), y1 = AMotionEvent_getY(event, 1);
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
            float x0 = AMotionEvent_getX(event, 0), y0 = AMotionEvent_getY(event, 0);
            float x1 = AMotionEvent_getX(event, 1), y1 = AMotionEvent_getY(event, 1);
            float dist = std::hypot(x1 - x0, y1 - y0);
            float midX = 0.5f * (x0 + x1);
            float midY = 0.5f * (y0 + y1);

            if (engine->trackingPinch) {
                engine->pendingInput.zoomDelta += (dist - engine->lastPinchDist) * 0.03f;
                engine->pendingInput.lookDeltaX += (midX - engine->lastMidX);
                engine->pendingInput.lookDeltaY -= (midY - engine->lastMidY);
            }
            engine->lastPinchDist = dist;
            engine->lastMidX = midX;
            engine->lastMidY = midY;
            engine->trackingPinch = true;
            engine->trackingSingle = false;
            return 1;
        }
        if (pointerCount == 1) {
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
                    engine->pendingInput.lookDeltaX += (x - engine->lastTouchX);
                    engine->pendingInput.lookDeltaY += (engine->lastTouchY - y);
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
                engine->pendingInput.actionPressed = true;
                engine->lastTapTime = -1.0;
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
            if (source != nullptr) source->process(app, source);
            if (app->destroyRequested) {
                termDisplay(&engine);
                return;
            }
            timeoutMs = 0;
        }

        if (engine.animating && engine.display != EGL_NO_DISPLAY && engine.surface != EGL_NO_SURFACE && engine.game) {
            double now = getTimeSeconds();
            float dt = static_cast<float>(std::min(now - engine.lastFrameTime, 0.05));
            engine.lastFrameTime = now;

            eglQuerySurface(engine.display, engine.surface, EGL_WIDTH, &engine.width);
            eglQuerySurface(engine.display, engine.surface, EGL_HEIGHT, &engine.height);

            engine.game->onUpdate(dt, engine.pendingInput);
            engine.pendingInput = AppInput{};
            engine.game->onRender(engine.width, engine.height, now);
            eglSwapBuffers(engine.display, engine.surface);
        }
    }

    termDisplay(&engine);
}

#else

struct DesktopState {
    AppInput pendingInput;
    bool mouseDragging = false;
    double lastMouseX = 0.0;
    double lastMouseY = 0.0;
    bool vsyncEnabled = true;
};

static void ensureWorkingDirectory(const char* argv0) {
    namespace fs = std::filesystem;
    std::error_code ec;
    auto hasShaders = [&](const fs::path& dir) {
        return fs::exists(dir / "shaders" / "vertex.glsl", ec);
    };

    if (hasShaders(fs::current_path(ec))) return;

    const fs::path rel[] = {fs::path(".."), fs::path("../..")};
    for (const auto& c : rel) {
        if (hasShaders(c)) {
            fs::current_path(c, ec);
            return;
        }
    }

    if (argv0 && argv0[0] != '\0') {
        fs::path exeDir = fs::weakly_canonical(fs::path(argv0), ec).parent_path();
        const fs::path exeCandidates[] = {exeDir, exeDir.parent_path(), exeDir.parent_path().parent_path()};
        for (const auto& c : exeCandidates) {
            if (!c.empty() && hasShaders(c)) {
                fs::current_path(c, ec);
                return;
            }
        }
    }
}

static void printHelp(const char* exeName) {
    std::printf(
        "Usage: %s [--no-vsync] [--help]\n\n"
        "Controls:\n"
        "  Left Drag       Pan / look\n"
        "  Mouse Wheel     Zoom\n"
        "  W / A / S / D   Move\n"
        "  F               Toggle detail mode (double-tap on Android)\n"
        "  T               Cycle color palette (3-finger tap on Android)\n"
        "  V               Toggle V-Sync ON / OFF\n"
        "  R               Reload shaders from disk\n"
        "  Esc             Quit\n",
        exeName ? exeName : "CrossPlatformApp");
}

static void mouseButtonCallback(GLFWwindow* window, int button, int action, int mods) {
    (void)mods;
    auto* state = static_cast<DesktopState*>(glfwGetWindowUserPointer(window));
    if (button == GLFW_MOUSE_BUTTON_LEFT) {
        if (action == GLFW_PRESS) {
            state->mouseDragging = true;
            glfwGetCursorPos(window, &state->lastMouseX, &state->lastMouseY);
        } else if (action == GLFW_RELEASE) {
            state->mouseDragging = false;
        }
    }
}

static void cursorPosCallback(GLFWwindow* window, double xpos, double ypos) {
    auto* state = static_cast<DesktopState*>(glfwGetWindowUserPointer(window));
    if (!state->mouseDragging) return;
    state->pendingInput.lookDeltaX += static_cast<float>(xpos - state->lastMouseX);
    state->pendingInput.lookDeltaY += static_cast<float>(state->lastMouseY - ypos);
    state->lastMouseX = xpos;
    state->lastMouseY = ypos;
}

static void scrollCallback(GLFWwindow* window, double xoffset, double yoffset) {
    (void)xoffset;
    auto* state = static_cast<DesktopState*>(glfwGetWindowUserPointer(window));
    state->pendingInput.zoomDelta += static_cast<float>(yoffset);
}

static void keyCallback(GLFWwindow* window, int key, int scancode, int action, int mods) {
    (void)scancode; (void)mods;
    auto* state = static_cast<DesktopState*>(glfwGetWindowUserPointer(window));
    if (action != GLFW_PRESS) return;

    if (key == GLFW_KEY_ESCAPE) glfwSetWindowShouldClose(window, GLFW_TRUE);
    if (key == GLFW_KEY_F) state->pendingInput.actionPressed = true;
    if (key == GLFW_KEY_T) state->pendingInput.altActionPressed = true;
    if (key == GLFW_KEY_R) state->pendingInput.reloadPressed = true;
    if (key == GLFW_KEY_V) {
        state->vsyncEnabled = !state->vsyncEnabled;
        glfwSwapInterval(state->vsyncEnabled ? 1 : 0);
    }
}

int main(int argc, char** argv) {
    DesktopState state;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--no-vsync") == 0) {
            state.vsyncEnabled = false;
        } else if (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0) {
            printHelp(argv[0]);
            return 0;
        }
    }

    ensureWorkingDirectory(argc > 0 ? argv[0] : nullptr);
    printHelp(argc > 0 ? argv[0] : nullptr);

    if (!glfwInit()) {
        LOGE("Failed to initialize GLFW");
        return -1;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif

    int winW = 1280, winH = 720;
    if (GLFWmonitor* primary = glfwGetPrimaryMonitor()) {
        int wx = 0, wy = 0, ww = 0, wh = 0;
        glfwGetMonitorWorkarea(primary, &wx, &wy, &ww, &wh);
        if (ww > 0 && wh > 0) {
            winW = std::min(winW, std::max(640, ww - 40));
            winH = std::min(winH, std::max(480, wh - 60));
        }
    }

    GLFWwindow* window = glfwCreateWindow(winW, winH, "CrossPlatformApp", nullptr, nullptr);
    if (!window) {
        glfwTerminate();
        return -1;
    }

    glfwSetWindowUserPointer(window, &state);
    glfwMakeContextCurrent(window);
    glfwSwapInterval(state.vsyncEnabled ? 1 : 0);
    glfwSetMouseButtonCallback(window, mouseButtonCallback);
    glfwSetCursorPosCallback(window, cursorPosCallback);
    glfwSetScrollCallback(window, scrollCallback);
    glfwSetKeyCallback(window, keyCallback);

    if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress))) {
        LOGE("Failed to initialize GLAD");
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    {
        App app;
        double lastFrame = getTimeSeconds();
        double fpsStart = lastFrame;
        int fpsFrames = 0;
        double fps = 0.0;
        double frameMs = 0.0;
        char titleBuf[256];

        app.formatWindowTitle(titleBuf, sizeof(titleBuf), fps, frameMs, state.vsyncEnabled);
        glfwSetWindowTitle(window, titleBuf);

        while (!glfwWindowShouldClose(window)) {
            double now = getTimeSeconds();
            float dt = static_cast<float>(std::min(now - lastFrame, 0.05));
            lastFrame = now;

            if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) state.pendingInput.moveForward += 1.0f;
            if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) state.pendingInput.moveForward -= 1.0f;
            if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) state.pendingInput.moveRight   += 1.0f;
            if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) state.pendingInput.moveRight   -= 1.0f;
            if (glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS)      state.pendingInput.moveUp += 1.0f;
            if (glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS) state.pendingInput.moveUp -= 1.0f;

            app.onUpdate(dt, state.pendingInput);
            state.pendingInput = AppInput{};

            int fbW = 0, fbH = 0;
            glfwGetFramebufferSize(window, &fbW, &fbH);
            if (fbW > 0 && fbH > 0) {
                app.onRender(fbW, fbH, now);
            }

            glfwSwapBuffers(window);
            glfwPollEvents();

            fpsFrames++;
            double afterSwap = getTimeSeconds();
            if (afterSwap - fpsStart >= 0.25) {
                fps = fpsFrames / (afterSwap - fpsStart);
                frameMs = 1000.0 / std::max(fps, 1e-6);
                fpsFrames = 0;
                fpsStart = afterSwap;
                app.formatWindowTitle(titleBuf, sizeof(titleBuf), fps, frameMs, state.vsyncEnabled);
                glfwSetWindowTitle(window, titleBuf);
            }
        }
    }

    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}

#endif
