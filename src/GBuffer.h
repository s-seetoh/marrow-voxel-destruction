#pragma once
#include <GL/glew.h>

// The deferred renderer's G-buffer: albedo + metallic, normal + roughness, emission, and depth, at window size.
class GBuffer {
public:
    GBuffer();
    ~GBuffer();
    GBuffer(const GBuffer&) = delete;
    GBuffer& operator=(const GBuffer&) = delete;

    // Binds and clears it for the geometry pass, (re)allocating it if the window size changed.
    void begin(int width, int height);
    // Binds albedo/metal, normal/rough, emission and depth to four consecutive texture units.
    void bind(int firstUnit) const;
    void drawFullscreen() const; // the lighting pass: one triangle covering the screen

private:
    void allocate(int width, int height);
    void release();

    GLuint fbo_ = 0, emptyVao_ = 0;
    GLuint textures_[4] = {}; // albedo/metal, normal/rough, emission, depth
    int width_ = 0, height_ = 0;
};
