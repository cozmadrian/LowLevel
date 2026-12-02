#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <iostream>
#include <algorithm>

#include "Shaders.h"
#include "ScreenQuad.h"
#include "KerrCamera.h"

using namespace std;

// Global flags and simulation state
bool isHighRes = false;
bool reloadShaderRequested = false;

float M = 1.0f;
float a = 0.99f;
KerrCam camera(20.0f, 82.0f);

void key_callback(GLFWwindow* window, int key, int scancode, int action, int mods) {
    if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS)
        glfwSetWindowShouldClose(window, GLFW_TRUE);
        
    if (key == GLFW_KEY_H && action == GLFW_PRESS) {
        isHighRes = !isHighRes;
        cout << "Mode: " << (isHighRes ? "HIGH RES" : "LOW RES") << endl;
    }

    if (key == GLFW_KEY_R && action == GLFW_PRESS) {
        reloadShaderRequested = true;
        cout << "Reloading shaders from disk..." << endl;
    }

    if (action == GLFW_PRESS || action == GLFW_REPEAT) {
        if (key == GLFW_KEY_UP)    camera.theta0_deg = max(5.0f, camera.theta0_deg - 2.0f);
        if (key == GLFW_KEY_DOWN)  camera.theta0_deg = min(175.0f, camera.theta0_deg + 2.0f);
        if (key == GLFW_KEY_RIGHT) a = min(0.998f, a + 0.02f);
        if (key == GLFW_KEY_LEFT)  a = max(0.0f, a - 0.02f);
        if (key == GLFW_KEY_W)     camera.r0 = max(4.0f, camera.r0 - 1.0f);
        if (key == GLFW_KEY_S)     camera.r0 = min(60.0f, camera.r0 + 1.0f);
    }
}

int main() {
    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif

    GLFWwindow* window = glfwCreateWindow(800, 800, "Kerr Black-Hole Simulation", NULL, NULL);
    if (!window) {
        glfwTerminate();
        return -1;
    }
    glfwMakeContextCurrent(window);
    glfwSetKeyCallback(window, key_callback);

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        cout << "Failed to initialize GLAD" << endl;
        return -1;
    }

    // Load your specific shader filenames
    Shader blackHoleShader("shaders/vertex.glsl", "shaders/blackhole.glsl");
    ScreenQuad screenQuad;

    // Offscreen Framebuffer Object (FBO) for fast low-resolution preview
    int lowHeight = 150;
    int lowWidth = 150;

    unsigned int fbo, lowResTexture;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);

    glGenTextures(1, &lowResTexture);
    glBindTexture(GL_TEXTURE_2D, lowResTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, lowWidth, lowHeight, 0, GL_RGB, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, lowResTexture, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    // Main render loop
    while (!glfwWindowShouldClose(window)) {
        if (reloadShaderRequested) {
            glDeleteProgram(blackHoleShader.ID);
            blackHoleShader = Shader("shaders/vertex.glsl", "shaders/blackhole.glsl");
            reloadShaderRequested = false;
        }

        float currentTime = (float)glfwGetTime();
        int winWidth, winHeight;
        glfwGetFramebufferSize(window, &winWidth, &winHeight);
        float aspect = (winHeight > 0) ? (float)winWidth / (float)winHeight : 1.0f;

        // Bind shader and update uniforms
        blackHoleShader.use();
        blackHoleShader.setFloat("u_time", currentTime);
        blackHoleShader.setFloat("u_aspect", aspect);
        blackHoleShader.setBool("u_highRes", isHighRes);
        blackHoleShader.setFloat("u_M", M);
        blackHoleShader.setFloat("u_a", a);

        // Precompute and upload camera metric constants
        camera.uploadUniforms(blackHoleShader, a, M);

        if (isHighRes) {
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glViewport(0, 0, winWidth, winHeight);
            blackHoleShader.setVec2("u_resolution", (float)winWidth, (float)winHeight);
            screenQuad.draw();
        } else {
            int targetLowWidth = max(1, (int)(lowHeight * aspect));
            if (targetLowWidth != lowWidth) {
                lowWidth = targetLowWidth;
                glBindTexture(GL_TEXTURE_2D, lowResTexture);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, lowWidth, lowHeight, 0, GL_RGB, GL_UNSIGNED_BYTE, NULL);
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

    // Cleanup resources
    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &lowResTexture);
    glDeleteProgram(blackHoleShader.ID);
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}



