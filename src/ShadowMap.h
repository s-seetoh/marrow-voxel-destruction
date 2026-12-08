#pragma once
#include <GL/glew.h>
#include <glm/glm.hpp>

// Depth-only render target for a directional light, sampled with hardware depth comparison (sampler2DShadow).
class ShadowMap {
public:
    explicit ShadowMap(int size);
    ~ShadowMap();
    ShadowMap(const ShadowMap&) = delete;
    ShadowMap& operator=(const ShadowMap&) = delete;

    // Light-space matrix for a sun shining along -lightDir onto a square of half-width `radius` around the origin.
    static glm::mat4 lightSpace(const glm::vec3& lightDir, float radius);

    void beginDepthPass() const; // binds the FBO; caller draws the scene with the depth shader
    void endDepthPass(int viewportW, int viewportH) const;
    void bind(GLuint unit) const;

private:
    int size_;
    GLuint fbo_ = 0, depth_ = 0;
};
