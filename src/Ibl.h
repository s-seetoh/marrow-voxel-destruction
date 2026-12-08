#pragma once
#include <GL/glew.h>
#include <string>

// Image-based lighting (split-sum): bakes an environment cubemap, then from it a diffuse irradiance map,
// a GGX-prefiltered specular map with one roughness per mip, and the environment BRDF lookup table.
// Throws std::runtime_error if the HDR file can't be loaded.
class Ibl {
public:
    // hdrPath empty = the built-in procedural sky (no sun; the sun is the analytic light).
    // cubeVao draws the unit cube (36 vertices, position at attribute 0).
    Ibl(const std::string& hdrPath, GLuint cubeVao);
    ~Ibl();
    Ibl(const Ibl&) = delete;
    Ibl& operator=(const Ibl&) = delete;

    // Binds env, irradiance, prefiltered and BRDF LUT to four consecutive texture units starting at firstUnit.
    void bind(int firstUnit) const;
    static constexpr int kPrefilterMips = 5; // roughness 0, 0.25, 0.5, 0.75, 1
    const std::string& source() const { return source_; }

private:
    GLuint env_ = 0, irradiance_ = 0, prefiltered_ = 0, brdfLut_ = 0;
    std::string source_;
};
