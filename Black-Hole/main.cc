#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <iostream>
#include <algorithm>
#include <string>
#include <cmath>
#include <cstdio>

#include "Shaders.h"
#include "ScreenQuad.h"
#include "KerrCamera.h"

#define STB_IMAGE_IMPLEMENTATION
#include <stb/stb_image.h>

using namespace std;

// Global flags and simulation state
bool isHighRes = false;
bool reloadShaderRequested = false;
bool toggleSkyRequested = false;
int activeSkyIndex = 0;

const char* SKYBOX_DIRS[2] = {
    "assets/skybox_milkyway",
    "assets/skybox_starmap"
};

// Interactive preview state (drops to Low Res while moving or resizing)
double lastInteractionTime = 0.0;
bool wasHighResBeforeInteraction = false;

int currentTile = 0;
const int TOTAL_TILES = 12;
float M = 1.5f;
float a = 0.6f;
KerrCam camera(20.0f, 82.0f);

// Temporarily switch to Low Res during movement or window resizing
void triggerInteractivePreview() {
    currentTile = 0;
    if (isHighRes) {
        wasHighResBeforeInteraction = true;
        isHighRes = false;
    }
    lastInteractionTime = glfwGetTime();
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
        unsigned char* data = stbi_load(path.c_str(), &w, &h, &nrChannels, 4);
        if (data) {
            glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
            faceW = w;
            faceH = h;
            stbi_image_free(data);
        } else {
            cout << "ERROR: Failed to load cubemap face: " << path << endl;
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
        cout << "Loaded skybox cubemap (" << folder << "): 6x " << faceW << "x" << faceH << endl;
    }
    return allOk;
}

// Mouse state variables
bool mouseCaptured = false;
double lastMouseX = 400.0, lastMouseY = 400.0;
bool firstMouse = true;
double lastFrameTime = 0.0;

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

    float xoffset = (float)(xpos - lastMouseX);
    float yoffset = (float)(lastMouseY - ypos);
    lastMouseX = xpos;
    lastMouseY = ypos;

    camera.processMouse(xoffset, yoffset);
    triggerInteractivePreview();
}

// Two-finger trackpad scroll / mouse wheel: smooth telephoto zoom (FOV)
void scroll_callback(GLFWwindow* window, double xoffset, double yoffset) {
    (void)window; (void)xoffset;
    camera.fov = std::clamp(camera.fov - (float)yoffset * 0.03f, 0.15f, 1.5f);
    triggerInteractivePreview();
}

void updateWindowTitle(GLFWwindow* window) {
    float r_horizon = M + std::sqrt(std::max(0.0f, M * M - a * a));
    const char* zone = (camera.r0 <= r_horizon) ? " [INSIDE HORIZON]" : "";
    char titleBuffer[128];
    snprintf(titleBuffer, sizeof(titleBuffer), "Kerr Black-Hole | a = %.3f | r0 = %.2f%s", a, camera.r0, zone);
    glfwSetWindowTitle(window, titleBuffer);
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
        updateWindowTitle(window);
        triggerInteractivePreview();
    }
}

void key_callback(GLFWwindow* window, int key, int scancode, int action, int mods) {
    (void)scancode; (void)mods;
    if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS)
        glfwSetWindowShouldClose(window, GLFW_TRUE);

    if (key == GLFW_KEY_H && action == GLFW_PRESS) {
        isHighRes = !isHighRes;
        wasHighResBeforeInteraction = false;
        currentTile = 0;
        cout << "Mode: " << (isHighRes ? "HIGH RES" : "LOW RES") << endl;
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
        if (key == GLFW_KEY_UP)    { camera.theta0 = max(0.05f, camera.theta0 - 0.03f); moved = true; }
        if (key == GLFW_KEY_DOWN)  { camera.theta0 = min(3.09f, camera.theta0 + 0.03f); moved = true; }
        if (key == GLFW_KEY_RIGHT) { a = min(0.998f, a + 0.02f); moved = true; }
        if (key == GLFW_KEY_LEFT)  { a = max(0.0f, a - 0.02f); moved = true; }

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

int main() {
    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif

    GLFWwindow* window = glfwCreateWindow(1920, 1080, "Kerr Black-Hole", NULL, NULL);

    if (!window) {
        glfwTerminate();
        return -1;
    }
    updateWindowTitle(window);

    glfwMakeContextCurrent(window);
    glfwSetKeyCallback(window, key_callback);
    glfwSetMouseButtonCallback(window, mouse_button_callback);
    glfwSetCursorPosCallback(window, cursor_pos_callback);
    glfwSetScrollCallback(window, scroll_callback);
    glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        cout << "Failed to initialize GLAD" << endl;
        return -1;
    }

    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);

    Shader blackHoleShader("shaders/vertex.glsl", "shaders/blackhole.glsl");
    ScreenQuad screenQuad;

    // Skymap cubemap texture
    unsigned int skyTexture = 0;
    glGenTextures(1, &skyTexture);
    loadSkyCubemap(skyTexture, SKYBOX_DIRS[activeSkyIndex]);

    // Offscreen Framebuffer Object (FBO) for fast low-resolution preview
    int lowHeight = 220;
    int lowWidth = 120;

    unsigned int fbo = 0, lowResTexture = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);

    glGenTextures(1, &lowResTexture);
    glBindTexture(GL_TEXTURE_2D, lowResTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, lowWidth, lowHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, lowResTexture, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    // Persistent FBO for progressive High-Res rendering
    unsigned int highResFbo = 0, highResTexture = 0;
    int highWidth = 800, highHeight = 800;
    glGenFramebuffers(1, &highResFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, highResFbo);

    glGenTextures(1, &highResTexture);
    glBindTexture(GL_TEXTURE_2D, highResTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, highWidth, highHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, highResTexture, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    lastFrameTime = glfwGetTime();

    while (!glfwWindowShouldClose(window)) {
        double currentTime = glfwGetTime();
        float deltaTime = (float)(currentTime - lastFrameTime);
        lastFrameTime = currentTime;
        processContinuousMovement(window, deltaTime);

        int winWidth, winHeight;
        glfwGetFramebufferSize(window, &winWidth, &winHeight);

        if (winWidth <= 0 || winHeight <= 0) {
            glfwPollEvents();
            continue;
        }

        if (wasHighResBeforeInteraction && (currentTime - lastInteractionTime) > 0.3) {
            isHighRes = true;
            wasHighResBeforeInteraction = false;
        }

        if (reloadShaderRequested) {
            glDeleteProgram(blackHoleShader.ID);
            blackHoleShader = Shader("shaders/vertex.glsl", "shaders/blackhole.glsl");
            reloadShaderRequested = false;
        }

        if (toggleSkyRequested) {
            loadSkyCubemap(skyTexture, SKYBOX_DIRS[activeSkyIndex]);
            toggleSkyRequested = false;
        }

        float aspect = (winHeight > 0) ? (float)winWidth / (float)winHeight : 1.0f;

        blackHoleShader.use();
        blackHoleShader.setFloat("u_time", (float)currentTime);
        blackHoleShader.setFloat("u_aspect", aspect);
        blackHoleShader.setBool("u_highRes", isHighRes);
        blackHoleShader.setFloat("u_M", M);
        blackHoleShader.setFloat("u_a", a);

        camera.uploadUniforms(blackHoleShader, a, M);

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_CUBE_MAP, skyTexture);
        glUniform1i(glGetUniformLocation(blackHoleShader.ID, "u_skyCube"), 0);

        if (isHighRes) {
            if (winWidth != highWidth || winHeight != highHeight) {
                highWidth = winWidth;
                highHeight = winHeight;
                glBindTexture(GL_TEXTURE_2D, highResTexture);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, highWidth, highHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
                currentTile = 0;
            }

            glBindFramebuffer(GL_FRAMEBUFFER, highResFbo);
            glViewport(0, 0, highWidth, highHeight);
            blackHoleShader.setVec2("u_resolution", (float)highWidth, (float)highHeight);

            if (currentTile < TOTAL_TILES) {
                int sliceHeight = (highHeight + TOTAL_TILES - 1) / TOTAL_TILES;
                int yStart = currentTile * sliceHeight;
                int actualHeight = min(sliceHeight, highHeight - yStart);

                if (actualHeight > 0) {
                    glEnable(GL_SCISSOR_TEST);
                    glScissor(0, yStart, highWidth, actualHeight);
                    screenQuad.draw();
                    glDisable(GL_SCISSOR_TEST);
                }
                currentTile++;
            }

            glBindFramebuffer(GL_READ_FRAMEBUFFER, highResFbo);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
            glBlitFramebuffer(0, 0, highWidth, highHeight,
                              0, 0, winWidth, winHeight,
                              GL_COLOR_BUFFER_BIT, GL_NEAREST);
        } else {
            int targetLowWidth = max(1, (int)(lowHeight * aspect));
            if (targetLowWidth != lowWidth) {
                lowWidth = targetLowWidth;
                glBindTexture(GL_TEXTURE_2D, lowResTexture);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, lowWidth, lowHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
            }

            glBindFramebuffer(GL_FRAMEBUFFER, fbo);
            glViewport(0, 0, lowWidth, lowHeight);
            blackHoleShader.setVec2("u_resolution", (float)lowWidth, (float)lowHeight);
            screenQuad.draw();

            glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
            glBlitFramebuffer(0, 0, lowWidth, lowHeight,
                              0, 0, winWidth, winHeight,
                              GL_COLOR_BUFFER_BIT, GL_NEAREST);
        }

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &lowResTexture);
    glDeleteFramebuffers(1, &highResFbo);
    glDeleteTextures(1, &highResTexture);
    glDeleteTextures(1, &skyTexture);
    glDeleteProgram(blackHoleShader.ID);
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
