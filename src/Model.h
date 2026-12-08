#pragma once
#include <GL/glew.h>
#include <glm/glm.hpp>
#include <string>
#include <vector>

class Shader;

// 1x1 white texture, bound when a surface has no base-colour or metallic-roughness texture.
GLuint makeWhiteTexture();

// A glTF 2.0 scene uploaded to the GPU: meshes, metallic-roughness materials and the node hierarchy.
// Throws std::runtime_error if the file cannot be loaded.
class Model {
public:
    explicit Model(const std::string& path);
    ~Model();
    Model(const Model&) = delete;
    Model& operator=(const Model&) = delete;

    void draw(const Shader& shader, const glm::mat4& transform) const;

    // World-space bounds of the default scene, for framing the camera.
    glm::vec3 boundsMin{0.0f}, boundsMax{0.0f};

private:
    struct Primitive {
        GLuint vao = 0;
        GLenum mode = GL_TRIANGLES;
        GLsizei count = 0;
        GLenum indexType = 0;      // 0 = non-indexed
        size_t indexOffset = 0;
        int material = -1;
    };
    struct Material {
        glm::vec4 baseColor{1.0f};
        GLuint baseColorTex = 0;   // 0 = use the white fallback
        float metallic = 1.0f, roughness = 1.0f; // glTF defaults
        GLuint metallicRoughnessTex = 0;         // G = roughness, B = metallic; 0 = white fallback
        bool doubleSided = false;
    };
    struct DrawCall {
        int primitive;
        glm::mat4 world;
    };

    std::vector<GLuint> buffers_;
    std::vector<GLuint> textures_;
    std::vector<Primitive> primitives_;
    std::vector<Material> materials_;
    std::vector<DrawCall> draws_;
    GLuint whiteTex_ = 0;
};
