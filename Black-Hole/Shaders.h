#pragma once
#ifdef __ANDROID__
#include <GLES3/gl3.h>
#include <android/asset_manager.h>
#include <android/log.h>
inline AAssetManager* g_androidAssetManager = nullptr;
#else
#include <glad/glad.h>
#endif
#include <string>
#include <fstream>
#include <sstream>
#include <iostream>

class Shader {
public:
    unsigned int ID = 0;

    Shader() = default;

    Shader(const char* vertexPath, const char* fragmentPath) {
        std::string vertexCode = loadFile(vertexPath);
        std::string fragmentCode = loadFile(fragmentPath);

#ifndef __ANDROID__
        // Allow desktop OpenGL 3.3 Core to compile the ES 3.00 shader files
        vertexCode = adaptEsToDesktop330(vertexCode);
        fragmentCode = adaptEsToDesktop330(fragmentCode);
#endif

        if (vertexCode.empty() || fragmentCode.empty()) {
            return;
        }

        const char* vShaderCode = vertexCode.c_str();
        const char* fShaderCode = fragmentCode.c_str();

        unsigned int vertex = glCreateShader(GL_VERTEX_SHADER);
        glShaderSource(vertex, 1, &vShaderCode, NULL);
        glCompileShader(vertex);
        checkCompileErrors(vertex, "VERTEX");

        unsigned int fragment = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(fragment, 1, &fShaderCode, NULL);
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
        glUniform1i(glGetUniformLocation(ID, name.c_str()), (int)value);
    }
    void setFloat(const std::string& name, float value) const {
        glUniform1f(glGetUniformLocation(ID, name.c_str()), value);
    }
    void setVec2(const std::string& name, float x, float y) const {
        glUniform2f(glGetUniformLocation(ID, name.c_str()), x, y);
    }

private:
    static std::string loadFile(const char* path) {
#ifdef __ANDROID__
        if (g_androidAssetManager != nullptr) {
            AAsset* asset = AAssetManager_open(g_androidAssetManager, path, AASSET_MODE_BUFFER);
            if (!asset) {
                __android_log_print(ANDROID_LOG_ERROR, "BlackHole", "Failed to open shader asset: %s", path);
                return "";
            }
            off_t len = AAsset_getLength(asset);
            std::string content(static_cast<size_t>(len), '\0');
            if (len > 0) {
                AAsset_read(asset, &content[0], static_cast<size_t>(len));
            }
            AAsset_close(asset);
            return content;
        }
#endif
        std::ifstream shaderFile;
        shaderFile.exceptions(std::ifstream::failbit | std::ifstream::badbit);
        try {
            shaderFile.open(path);
            std::stringstream shaderStream;
            shaderStream << shaderFile.rdbuf();
            shaderFile.close();
            return shaderStream.str();
        } catch (std::ifstream::failure& e) {
            std::cout << "ERROR::SHADER::FILE_NOT_SUCCESSFULLY_READ: " << e.what() << std::endl;
            return "";
        }
    }

#ifndef __ANDROID__
    static std::string adaptEsToDesktop330(std::string src) {
        const std::string esHeader = "#version 300 es";
        size_t pos = src.find(esHeader);
        if (pos != std::string::npos) {
            src.replace(pos, esHeader.size(), "#version 330 core");
        }
        // Remove ES precision statements cleanly for strict desktop OpenGL 3.3 Core compilers
        std::istringstream in(src);
        std::ostringstream out;
        std::string line;
        while (std::getline(in, line)) {
            if (line.rfind("precision ", 0) == 0) {
                continue;
            }
            out << line << '\n';
        }
        return out.str();
    }
#endif

    void checkCompileErrors(unsigned int shader, std::string type) {
        int success;
        char infoLog[1024];
        if (type != "PROGRAM") {
            glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
            if (!success) {
                glGetShaderInfoLog(shader, 1024, NULL, infoLog);
#ifdef __ANDROID__
                __android_log_print(ANDROID_LOG_ERROR, "BlackHole", "SHADER_COMPILATION_ERROR (%s): %s", type.c_str(), infoLog);
#else
                std::cout << "ERROR::SHADER_COMPILATION_ERROR of type: " << type << "\n" << infoLog << std::endl;
#endif
            }
        } else {
            glGetProgramiv(shader, GL_LINK_STATUS, &success);
            if (!success) {
                glGetProgramInfoLog(shader, 1024, NULL, infoLog);
#ifdef __ANDROID__
                __android_log_print(ANDROID_LOG_ERROR, "BlackHole", "PROGRAM_LINKING_ERROR (%s): %s", type.c_str(), infoLog);
#else
                std::cout << "ERROR::PROGRAM_LINKING_ERROR of type: " << type << "\n" << infoLog << std::endl;
#endif
            }
        }
    }
};
