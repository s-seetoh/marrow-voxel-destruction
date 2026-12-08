#pragma once
#include <GL/glew.h>
#include <glm/glm.hpp>
#include <string>

// Full path of a shader file: the "shaders" folder next to the executable when there is one (a packaged
// build), otherwise the source tree's (a development build).
std::string shaderPath(const char* file);

// Owns one linked GL program. Throws std::runtime_error with the GL log on compile/link failure.
class Shader {
public:
    Shader(const std::string& vertPath, const std::string& fragPath);
    ~Shader();
    Shader(const Shader&) = delete;
    Shader& operator=(const Shader&) = delete;

    void use() const;
    void set(const char* name, const glm::mat4& m) const;
    void set(const char* name, const glm::vec2& v) const;
    void set(const char* name, const glm::vec3& v) const;
    void set(const char* name, const glm::vec4& v) const;
    void set(const char* name, float f) const;
    void set(const char* name, int i) const; // also sampler units
    void set(const char* name, const glm::vec4* v, int count) const; // arrays
    void set(const char* name, const glm::vec3* v, int count) const;

private:
    GLuint id_ = 0;
};
