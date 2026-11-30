#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <iostream>

using namespace std;

// Global flag to toggle between Low and High resolution modes
bool isHighRes = false;

// 1. Vertex Shader (Final: passes fullscreen quad coordinates directly)
const char* vertexShaderSource = R"(
#version 330 core
layout (location = 0) in vec2 aPos;
void main() {
    gl_Position = vec4(aPos, 0.0, 1.0);
}
)";

// 2. Fragment Shader (Implement Black Hole raymarching / geodesics here)
const char* fragmentShaderSource = R"(
#version 330 core
out vec4 FragColor;

uniform vec2 u_resolution;
uniform float u_time;
uniform float u_aspect;
uniform bool u_highRes; // Allows increasing raymarch step count in HD mode

void main() {
    // Centered screen coordinates in [-1, 1], adjusted for window aspect ratio
    vec2 uv = (gl_FragCoord.xy / u_resolution) * 2.0 - 1.0;
    uv.x *= u_aspect;

    // =========================================================
    // BLACK HOLE SIMULATION AREA
    // =========================================================
    vec3 color = vec3(0.0); // Default empty black space
    
    FragColor = vec4(color, 1.0);
}
)";

// Keyboard callback: ESC to close, H to toggle resolution
void key_callback(GLFWwindow* window, int key, int scancode, int action, int mods) {
    if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS)
        glfwSetWindowShouldClose(window, GLFW_TRUE);
        
    if (key == GLFW_KEY_H && action == GLFW_PRESS) {
        isHighRes = !isHighRes;
        cout << "Mode: " << (isHighRes ? "HIGH RES" : "LOW RES") << endl;
    }
}

int main() {
    // Initialize GLFW and configure OpenGL 3.3 Core context
    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif

    GLFWwindow* window = glfwCreateWindow(800, 800, "Black-Hole Simulation", NULL, NULL);
    if (!window) {
        glfwTerminate();
        return -1;
    }
    glfwMakeContextCurrent(window);
    glfwSetKeyCallback(window, key_callback);

    // Load OpenGL function pointers via GLAD
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        cout << "Failed to initialize GLAD" << endl;
        return -1;
    }

    // Compile and link shaders
    unsigned int vs = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vs, 1, &vertexShaderSource, NULL);
    glCompileShader(vs);
    unsigned int fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fs, 1, &fragmentShaderSource, NULL);
    glCompileShader(fs);
    unsigned int shaderProgram = glCreateProgram();
    glAttachShader(shaderProgram, vs);
    glAttachShader(shaderProgram, fs);
    glLinkProgram(shaderProgram);

    glDeleteShader(vs);
    glDeleteShader(fs);

    // Fullscreen quad geometry (VAO / VBO)
    float vertices[] = { -1,-1,  1,-1,  -1,1,  -1,1,  1,-1,  1,1 };
    unsigned int VAO, VBO;
    glGenVertexArrays(1, &VAO);
    glGenBuffers(1, &VBO);
    glBindVertexArray(VAO);
    glBindBuffer(GL_ARRAY_BUFFER, VBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), 0);
    glEnableVertexAttribArray(0);

    // Offscreen Framebuffer Object (FBO) for fast low-resolution preview
    int lowHeight = 150;
    int lowWidth = 150;

    unsigned int fbo, lowResTexture;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);

    // Create empty texture attachment
    glGenTextures(1, &lowResTexture);
    glBindTexture(GL_TEXTURE_2D, lowResTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, lowWidth, lowHeight, 0, GL_RGB, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, lowResTexture, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0); // Unbind FBO (return to default screen)

    // Main render loop
    while (!glfwWindowShouldClose(window)) {
        float currentTime = (float)glfwGetTime();
        int winWidth, winHeight;
        glfwGetFramebufferSize(window, &winWidth, &winHeight);
        
        float aspect = (winHeight > 0) ? (float)winWidth / (float)winHeight : 1.0f;

        // Bind shader program and update global uniforms
        glUseProgram(shaderProgram);
        glBindVertexArray(VAO);
        
        glUniform1f(glGetUniformLocation(shaderProgram, "u_time"), currentTime);
        glUniform1f(glGetUniformLocation(shaderProgram, "u_aspect"), aspect);
        glUniform1i(glGetUniformLocation(shaderProgram, "u_highRes"), isHighRes);

        if (isHighRes) {
            // --- HIGH-RES MODE: Render directly to the main window ---
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glViewport(0, 0, winWidth, winHeight);
            glUniform2f(glGetUniformLocation(shaderProgram, "u_resolution"), (float)winWidth, (float)winHeight);
            glDrawArrays(GL_TRIANGLES, 0, 6);
        } else {
            // --- LOW-RES MODE: Render to small FBO, then upscale ---
            int targetLowWidth = max(1, (int)(lowHeight * aspect));
            if (targetLowWidth != lowWidth) {
                lowWidth = targetLowWidth;
                glBindTexture(GL_TEXTURE_2D, lowResTexture);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, lowWidth, lowHeight, 0, GL_RGB, GL_UNSIGNED_BYTE, NULL);
            }

            // Pass 1: Render scene into low-res FBO
            glBindFramebuffer(GL_FRAMEBUFFER, fbo);
            glViewport(0, 0, lowWidth, lowHeight);
            glUniform2f(glGetUniformLocation(shaderProgram, "u_resolution"), (float)lowWidth, (float)lowHeight);
            glDrawArrays(GL_TRIANGLES, 0, 6);

            // Pass 2: Blit (stretch) low-res FBO onto main window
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
    glDeleteVertexArrays(1, &VAO);
    glDeleteBuffers(1, &VBO);
    glDeleteProgram(shaderProgram);
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}


