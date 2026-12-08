#include "Ibl.h"
#include "Shader.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <stb_image.h>

#include <filesystem>
#include <stdexcept>

namespace {

constexpr int kEnvSize = 512, kIrradianceSize = 32, kPrefilterSize = 128, kLutSize = 512;

GLuint makeCubemap(int size, bool mipmapped) {
    GLuint id;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_CUBE_MAP, id);
    for (int face = 0; face < 6; ++face)
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, 0, GL_RGBA16F, size, size, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, mipmapped ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    for (GLenum wrap : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R})
        glTexParameteri(GL_TEXTURE_CUBE_MAP, wrap, GL_CLAMP_TO_EDGE);
    if (mipmapped) glGenerateMipmap(GL_TEXTURE_CUBE_MAP); // allocate the chain
    return id;
}

// Renders the cube once per face (at a given mip) into target, using shader with uView/uProj set per face.
void renderFaces(const Shader& shader, GLuint target, int size, int mip, GLuint fbo, GLuint cubeVao) {
    static const glm::mat4 kProj = glm::perspective(glm::radians(90.0f), 1.0f, 0.1f, 10.0f);
    static const glm::mat4 kViews[6] = {
        glm::lookAt(glm::vec3(0), {1, 0, 0}, {0, -1, 0}),  glm::lookAt(glm::vec3(0), {-1, 0, 0}, {0, -1, 0}),
        glm::lookAt(glm::vec3(0), {0, 1, 0}, {0, 0, 1}),   glm::lookAt(glm::vec3(0), {0, -1, 0}, {0, 0, -1}),
        glm::lookAt(glm::vec3(0), {0, 0, 1}, {0, -1, 0}),  glm::lookAt(glm::vec3(0), {0, 0, -1}, {0, -1, 0}),
    };
    shader.set("uProj", kProj);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, size, size);
    glBindVertexArray(cubeVao);
    for (int face = 0; face < 6; ++face) {
        shader.set("uView", kViews[face]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, target, mip);
        glClear(GL_COLOR_BUFFER_BIT);
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }
}

} // namespace

Ibl::Ibl(const std::string& hdrPath, GLuint cubeVao) {
    // Bake state: we look at the cube from inside and need neither depth nor culling.
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
    GLuint fbo;
    glGenFramebuffers(1, &fbo);

    // 1. Environment radiance cubemap.
    GLuint equirect = 0;
    if (!hdrPath.empty()) {
        int w, h, n;
        stbi_set_flip_vertically_on_load(0);
        float* data = stbi_loadf(hdrPath.c_str(), &w, &h, &n, 3);
        if (!data) throw std::runtime_error("Cannot load environment " + hdrPath + ": " + stbi_failure_reason());
        glGenTextures(1, &equirect);
        glBindTexture(GL_TEXTURE_2D, equirect);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB16F, w, h, 0, GL_RGB, GL_FLOAT, data);
        stbi_image_free(data);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        source_ = std::filesystem::path(hdrPath).filename().string();
    } else {
        source_ = "procedural sky";
    }
    env_ = makeCubemap(kEnvSize, true);
    {
        Shader s(shaderPath("ibl_cube.vert"), shaderPath("ibl_env.frag"));
        s.use();
        s.set("uFromImage", int(equirect != 0));
        s.set("uEquirect", 0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, equirect);
        renderFaces(s, env_, kEnvSize, 0, fbo, cubeVao);
    }
    glDeleteTextures(1, &equirect);
    glBindTexture(GL_TEXTURE_CUBE_MAP, env_);
    glGenerateMipmap(GL_TEXTURE_CUBE_MAP); // the convolutions read blurrier mips to cut noise

    glActiveTexture(GL_TEXTURE0);
    // 2. Diffuse irradiance.
    irradiance_ = makeCubemap(kIrradianceSize, false);
    {
        Shader s(shaderPath("ibl_cube.vert"), shaderPath("ibl_irradiance.frag"));
        s.use();
        s.set("uEnv", 0);
        glBindTexture(GL_TEXTURE_CUBE_MAP, env_);
        renderFaces(s, irradiance_, kIrradianceSize, 0, fbo, cubeVao);
    }

    // 3. Specular, one roughness per mip.
    prefiltered_ = makeCubemap(kPrefilterSize, true);
    {
        Shader s(shaderPath("ibl_cube.vert"), shaderPath("ibl_prefilter.frag"));
        s.use();
        s.set("uEnv", 0);
        s.set("uEnvSize", float(kEnvSize));
        glBindTexture(GL_TEXTURE_CUBE_MAP, env_);
        for (int mip = 0; mip < kPrefilterMips; ++mip) {
            s.set("uRoughness", float(mip) / float(kPrefilterMips - 1));
            renderFaces(s, prefiltered_, kPrefilterSize >> mip, mip, fbo, cubeVao);
        }
    }
    glBindTexture(GL_TEXTURE_CUBE_MAP, prefiltered_);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAX_LEVEL, kPrefilterMips - 1);

    // 4. Environment BRDF lookup table.
    glGenTextures(1, &brdfLut_);
    glBindTexture(GL_TEXTURE_2D, brdfLut_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16F, kLutSize, kLutSize, 0, GL_RG, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    {
        Shader s(shaderPath("fullscreen.vert"), shaderPath("ibl_brdf.frag"));
        s.use();
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, brdfLut_, 0);
        glViewport(0, 0, kLutSize, kLutSize);
        glClear(GL_COLOR_BUFFER_BIT);
        glBindVertexArray(cubeVao); // any VAO; the triangle comes from gl_VertexID
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }

    glBindVertexArray(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &fbo);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
}

Ibl::~Ibl() {
    const GLuint textures[] = {env_, irradiance_, prefiltered_, brdfLut_};
    glDeleteTextures(4, textures);
}

void Ibl::bind(int firstUnit) const {
    const GLuint cubes[] = {env_, irradiance_, prefiltered_};
    for (int i = 0; i < 3; ++i) {
        glActiveTexture(GL_TEXTURE0 + firstUnit + i);
        glBindTexture(GL_TEXTURE_CUBE_MAP, cubes[i]);
    }
    glActiveTexture(GL_TEXTURE0 + firstUnit + 3);
    glBindTexture(GL_TEXTURE_2D, brdfLut_);
    glActiveTexture(GL_TEXTURE0);
}
