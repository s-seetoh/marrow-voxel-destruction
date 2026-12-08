#pragma once
#include "Shader.h"

#include <GL/glew.h>
#include <vector>

// HDR post-processing. The lighting pass draws into a 16-bit float target; end() builds a bloom mip chain
// (13-tap downsample, tent upsample), exposes, tone maps and gamma-corrects, then runs FXAA onto the window
// (the deferred G-buffer rules out MSAA).
class PostFx {
public:
    PostFx();
    ~PostFx();
    PostFx(const PostFx&) = delete;
    PostFx& operator=(const PostFx&) = delete;

    // Binds the HDR target, (re)allocating it if the window size changed.
    void begin(int width, int height);
    // Blooms, tone maps and anti-aliases onto the default framebuffer.
    void end(float exposure, float bloomStrength, bool fxaa);

private:
    void allocate(int width, int height);
    void release();

    struct Mip {
        GLuint tex;
        int w, h;
    };
    Shader down_, up_, composite_, fxaa_;
    GLuint emptyVao_ = 0; // the fullscreen triangle needs no vertex data
    GLuint hdrFbo_ = 0, hdrTex_ = 0;
    GLuint ldrFbo_ = 0, ldrTex_ = 0; // tone-mapped frame, input to FXAA
    GLuint bloomFbo_ = 0;
    std::vector<Mip> bloom_;
    int width_ = 0, height_ = 0;
};
