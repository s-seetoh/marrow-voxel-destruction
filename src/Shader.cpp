#include "Shader.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif
#include <glm/gtc/type_ptr.hpp>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace {

std::string readFile(const std::string& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("Cannot open shader: " + path);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

GLuint compile(GLenum type, const std::string& path) {
    const std::string src = readFile(path);
    const char* p = src.c_str();
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &p, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetShaderInfoLog(s, sizeof log, nullptr, log);
        glDeleteShader(s);
        throw std::runtime_error(path + ":\n" + log);
    }
    return s;
}

} // namespace

std::string shaderPath(const char* file) {
    static const std::string dir = [] {
#ifdef _WIN32
        wchar_t exe[MAX_PATH];
        const DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
        if (n > 0 && n < MAX_PATH) {
            const std::filesystem::path beside = std::filesystem::path(exe).parent_path() / "shaders";
            if (std::filesystem::is_directory(beside)) return beside.string() + "/";
        }
#endif
        return std::string(SHADER_DIR);
    }();
    return dir + file;
}

Shader::Shader(const std::string& vertPath, const std::string& fragPath) {
    GLuint vs = compile(GL_VERTEX_SHADER, vertPath);
    GLuint fs = 0;
    try {
        fs = compile(GL_FRAGMENT_SHADER, fragPath);
    } catch (...) {
        glDeleteShader(vs);
        throw;
    }
    id_ = glCreateProgram();
    glAttachShader(id_, vs);
    glAttachShader(id_, fs);
    glLinkProgram(id_);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(id_, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetProgramInfoLog(id_, sizeof log, nullptr, log);
        glDeleteProgram(id_);
        throw std::runtime_error(std::string("Link failed:\n") + log);
    }
}

Shader::~Shader() { glDeleteProgram(id_); }

void Shader::use() const { glUseProgram(id_); }

void Shader::set(const char* name, const glm::mat4& m) const {
    glUniformMatrix4fv(glGetUniformLocation(id_, name), 1, GL_FALSE, glm::value_ptr(m));
}
void Shader::set(const char* name, const glm::vec2& v) const {
    glUniform2fv(glGetUniformLocation(id_, name), 1, glm::value_ptr(v));
}
void Shader::set(const char* name, const glm::vec3& v) const {
    glUniform3fv(glGetUniformLocation(id_, name), 1, glm::value_ptr(v));
}
void Shader::set(const char* name, const glm::vec4& v) const {
    glUniform4fv(glGetUniformLocation(id_, name), 1, glm::value_ptr(v));
}
void Shader::set(const char* name, const glm::vec4* v, int count) const {
    glUniform4fv(glGetUniformLocation(id_, name), count, glm::value_ptr(*v));
}
void Shader::set(const char* name, const glm::vec3* v, int count) const {
    glUniform3fv(glGetUniformLocation(id_, name), count, glm::value_ptr(*v));
}
void Shader::set(const char* name, int i) const { glUniform1i(glGetUniformLocation(id_, name), i); }
void Shader::set(const char* name, float f) const {
    glUniform1f(glGetUniformLocation(id_, name), f);
}
