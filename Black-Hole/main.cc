#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <iostream>

using namespace std;

// Variable globale pour basculer entre Basse et Haute résolution
bool isHighRes = false;

// --- SHADERS MINIMALISTES (Juste pour dessiner une forme géométrique simple) ---
const char* vertexShaderSource = R"(
#version 330 core
layout (location = 0) in vec2 aPos;
void main() {
    gl_Position = vec4(aPos, 0.0, 1.0);
}
)";

const char* fragmentShaderSource = R"(
#version 330 core
out vec4 FragColor;
uniform vec2 u_resolution;

void main() {
    // Coordonnées normalisées entre -1.0 et +1.0
    vec2 uv = (gl_FragCoord.xy / u_resolution) * 2.0 - 1.0;
    
    // we draw a rectangle in the middle
    // simple rotation
    float angle = 0.4;
    vec2 rotUV = vec2(
        uv.x * cos(angle) - uv.y * sin(angle),
        uv.x * sin(angle) + uv.y * cos(angle)
    );

    if (abs(rotUV.x) < 0.5 && abs(rotUV.y) < 0.5) {
        FragColor = vec4(1.0, 1.0, 1.0, 1.0); // White
    } else {
        FragColor = vec4(0.1, 0.1, 0.2, 1.0); // Blue background
    }
}
)";

// Détection de la touche H pour changer la résolution
void key_callback(GLFWwindow* window, int key, int scancode, int action, int mods) {
    if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS)
        glfwSetWindowShouldClose(window, GLFW_TRUE);
        
    if (key == GLFW_KEY_H && action == GLFW_PRESS) {
        isHighRes = !isHighRes;
        cout << "Mode : " << (isHighRes ? "HIGH RES" : "lOW RES") << endl;
    }
}

int main() {
	// initialize and checking the version compatibility
    glfwInit();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(800, 600, "Black-Hole | Low and High res", NULL, NULL);
    // first step making the context
    glfwMakeContextCurrent(window);
    glfwSetKeyCallback(window, key_callback);
    gladLoadGLLoader((GLADloadproc)glfwGetProcAddress);

    // 1. Shaders compilation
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

    // 2. Rectangle in the middle 
    float vertices[] = { -1,-1,  1,-1,  -1,1,  -1,1,  1,-1,  1,1 };
    unsigned int VAO, VBO;
    glGenVertexArrays(1, &VAO);
    glGenBuffers(1, &VBO);
    glBindVertexArray(VAO);
    glBindBuffer(GL_ARRAY_BUFFER, VBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), 0);
    glEnableVertexAttribArray(0);

    // =========================================================================
    // 3. Low Res canvas
    // =========================================================================
    int lowWidth = 100;  // Très basse résolution volontaire (8x plus petit)
    int lowHeight = 75;

    unsigned int fbo, lowResTexture;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);

    // empty texture that will recieve an image 
    glGenTextures(1, &lowResTexture);
    glBindTexture(GL_TEXTURE_2D, lowResTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, lowWidth, lowHeight, 0, GL_RGB, GL_UNSIGNED_BYTE, NULL);
    //glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    //glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    // attaching this texture on the rectangle
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, lowResTexture, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0); // On revient sur l'écran normal

    // =========================================================================
    // 4.Rendering
    // =========================================================================
    while (!glfwWindowShouldClose(window)) {
        int winWidth, winHeight;
        glfwGetFramebufferSize(window, &winWidth, &winHeight);

        glUseProgram(shaderProgram);
        glBindVertexArray(VAO);

        if (isHighRes) {
            // --- High res mode ---
            // draw directly on the screen
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glViewport(0, 0, winWidth, winHeight);
            glUniform2f(glGetUniformLocation(shaderProgram, "u_resolution"), (float)winWidth, (float)winHeight);
            
            glDrawArrays(GL_TRIANGLES, 0, 6);
        } 
        else {
            // --- Low res  ---
            // >step A: draw the small canvas (fbo) en 100x75
            glBindFramebuffer(GL_FRAMEBUFFER, fbo);
            glViewport(0, 0, lowWidth, lowHeight);
            glUniform2f(glGetUniformLocation(shaderProgram, "u_resolution"), (float)lowWidth, (float)lowHeight);
            
            glDrawArrays(GL_TRIANGLES, 0, 6);

            // Step B : copy (fbo) to main screen
            glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
            glBlitFramebuffer(0, 0, lowWidth, lowHeight, 
                              0, 0, winWidth, winHeight, 
                              GL_COLOR_BUFFER_BIT, GL_NEAREST);
        }

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    glfwTerminate();
    return 0;
}

