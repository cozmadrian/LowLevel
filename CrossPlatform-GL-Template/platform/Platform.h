#pragma once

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
inline AAssetManager* g_androidAssetManager = nullptr;
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  "CrossPlatformApp", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "CrossPlatformApp", __VA_ARGS__)
#else
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <cstdio>
#define LOGI(...) do { std::printf(__VA_ARGS__); std::printf("\n"); } while (0)
#define LOGE(...) do { std::fprintf(stderr, __VA_ARGS__); std::fprintf(stderr, "\n"); } while (0)
#endif

#include <stb/stb_image.h>

#include <algorithm>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

struct AppInput {
    float moveForward = 0.0f;
    float moveRight   = 0.0f;
    float moveUp      = 0.0f;
    float lookDeltaX  = 0.0f;
    float lookDeltaY  = 0.0f;
    float zoomDelta   = 0.0f;
    bool  actionPressed    = false; // 'F' on desktop, double-tap on Android
    bool  altActionPressed = false; // 'T' on desktop, 3-finger tap on Android
    bool  reloadPressed    = false; // 'R' on desktop
};

inline double getTimeSeconds() {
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

inline std::vector<unsigned char> loadBinaryAsset(const char* path) {
    std::vector<unsigned char> data;
#ifdef __ANDROID__
    if (g_androidAssetManager != nullptr) {
        AAsset* asset = AAssetManager_open(g_androidAssetManager, path, AASSET_MODE_BUFFER);
        if (!asset) {
            LOGE("Failed to open Android asset: %s", path);
            return data;
        }
        off_t len = AAsset_getLength(asset);
        if (len > 0) {
            data.resize(static_cast<size_t>(len));
            AAsset_read(asset, data.data(), static_cast<size_t>(len));
        }
        AAsset_close(asset);
        return data;
    }
    return data;
#else
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        LOGE("Failed to open asset file: %s", path);
        return data;
    }
    std::streamsize size = file.tellg();
    if (size > 0) {
        data.resize(static_cast<size_t>(size));
        file.seekg(0, std::ios::beg);
        file.read(reinterpret_cast<char*>(data.data()), size);
    }
    return data;
#endif
}

inline std::string loadTextAsset(const char* path) {
    std::vector<unsigned char> bytes = loadBinaryAsset(path);
    return std::string(bytes.begin(), bytes.end());
}

inline unsigned char* loadImageRGBA(const char* path, int* width, int* height) {
    std::vector<unsigned char> bytes = loadBinaryAsset(path);
    if (bytes.empty()) {
        return nullptr;
    }
    int channels = 0;
    return stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), width, height, &channels, 4);
}

class Shader {
public:
    unsigned int ID = 0;

    Shader() = default;

    Shader(const char* vertexPath, const char* fragmentPath) {
        std::string vertexCode = loadTextAsset(vertexPath);
        std::string fragmentCode = loadTextAsset(fragmentPath);

        if (vertexCode.empty() || fragmentCode.empty()) {
            return;
        }

        vertexCode = adaptShaderSource(std::move(vertexCode), false);
        fragmentCode = adaptShaderSource(std::move(fragmentCode), true);

        const char* vShaderCode = vertexCode.c_str();
        const char* fShaderCode = fragmentCode.c_str();

        unsigned int vertex = glCreateShader(GL_VERTEX_SHADER);
        glShaderSource(vertex, 1, &vShaderCode, nullptr);
        glCompileShader(vertex);
        checkCompileErrors(vertex, "VERTEX");

        unsigned int fragment = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(fragment, 1, &fShaderCode, nullptr);
        glCompileShader(fragment);
        checkCompileErrors(fragment, "FRAGMENT");

        ID = glCreateProgram();
        glAttachShader(ID, vertex);
        glAttachShader(ID, fragment);
        glLinkProgram(ID);
        checkCompileErrors(ID, "PROGRAM");

        glDeleteShader(vertex);
        glDeleteShader(fragment);
    }

    void use() const { glUseProgram(ID); }

    void setBool(const std::string& name, bool value) const {
        glUniform1i(glGetUniformLocation(ID, name.c_str()), static_cast<int>(value));
    }
    void setInt(const std::string& name, int value) const {
        glUniform1i(glGetUniformLocation(ID, name.c_str()), value);
    }
    void setFloat(const std::string& name, float value) const {
        glUniform1f(glGetUniformLocation(ID, name.c_str()), value);
    }
    void setVec2(const std::string& name, float x, float y) const {
        glUniform2f(glGetUniformLocation(ID, name.c_str()), x, y);
    }
    void setVec3(const std::string& name, float x, float y, float z) const {
        glUniform3f(glGetUniformLocation(ID, name.c_str()), x, y, z);
    }

private:
    static std::string adaptShaderSource(std::string src, bool isFragment) {
        src.erase(std::remove(src.begin(), src.end(), '\r'), src.end());

#ifdef __ANDROID__
        const bool hasFloatPrec = src.find("precision ") != std::string::npos &&
                                  src.find(" float;") != std::string::npos;
        const bool hasIntPrec = src.find("precision ") != std::string::npos &&
                                src.find(" int;") != std::string::npos;
        const bool hasCubePrec = src.find("precision ") != std::string::npos &&
                                 src.find(" samplerCube;") != std::string::npos;

        std::string extraPrec;
        if (!hasFloatPrec) extraPrec += "precision highp float;\n";
        if (isFragment && !hasIntPrec) extraPrec += "precision highp int;\n";
        if (isFragment && !hasCubePrec) extraPrec += "precision highp samplerCube;\n";

        std::istringstream in(src);
        std::ostringstream out;
        std::string line;
        bool wroteVersion = false;
        while (std::getline(in, line)) {
            if (!wroteVersion && line.rfind("#version", 0) == 0) {
                out << "#version 300 es\n";
                if (!extraPrec.empty()) {
                    out << extraPrec;
                    extraPrec.clear();
                }
                wroteVersion = true;
                continue;
            }
            out << line << '\n';
        }
        if (!wroteVersion) {
            return std::string("#version 300 es\n") + extraPrec + out.str();
        }
        return out.str();
#else
        (void)isFragment;
        std::istringstream in(src);
        std::ostringstream out;
        std::string line;
        bool wroteVersion = false;
        while (std::getline(in, line)) {
            if (!wroteVersion && line.rfind("#version", 0) == 0) {
                out << "#version 330 core\n";
                wroteVersion = true;
                continue;
            }
            size_t firstNonSpace = line.find_first_not_of(" \t");
            if (firstNonSpace != std::string::npos && line.compare(firstNonSpace, 10, "precision ") == 0) {
                continue;
            }
            out << line << '\n';
        }
        return out.str();
#endif
    }

    static void checkCompileErrors(unsigned int shader, const std::string& type) {
        int success = 0;
        char infoLog[1024];
        if (type != "PROGRAM") {
            glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
            if (!success) {
                glGetShaderInfoLog(shader, sizeof(infoLog), nullptr, infoLog);
                LOGE("SHADER_COMPILATION_ERROR (%s): %s", type.c_str(), infoLog);
            }
        } else {
            glGetProgramiv(shader, GL_LINK_STATUS, &success);
            if (!success) {
                glGetProgramInfoLog(shader, sizeof(infoLog), nullptr, infoLog);
                LOGE("PROGRAM_LINKING_ERROR (%s): %s", type.c_str(), infoLog);
            }
        }
    }
};

class ScreenQuad {
private:
    unsigned int VAO = 0;
    unsigned int VBO = 0;

public:
    ScreenQuad() {
        const float vertices[] = {
            -1.0f, -1.0f,
             1.0f, -1.0f,
            -1.0f,  1.0f,
            -1.0f,  1.0f,
             1.0f, -1.0f,
             1.0f,  1.0f
        };
        glGenVertexArrays(1, &VAO);
        glGenBuffers(1, &VBO);
        glBindVertexArray(VAO);
        glBindBuffer(GL_ARRAY_BUFFER, VBO);
        glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);
        glEnableVertexAttribArray(0);
    }

    ~ScreenQuad() {
        if (VAO) glDeleteVertexArrays(1, &VAO);
        if (VBO) glDeleteBuffers(1, &VBO);
    }

    void draw() const {
        glBindVertexArray(VAO);
        glDrawArrays(GL_TRIANGLES, 0, 6);
    }
};
