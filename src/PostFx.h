#pragma once
#include "Shader.h"

#include <GL/glew.h>
#include <vector>

// HDR rendering and bloom. The scene draws into a 4x MSAA 16-bit float target; end() resolves it, builds a
// bloom mip chain (13-tap downsample, tent upsample), then exposes, tone maps and gamma-corrects onto the window.
class PostFx {
public:
    PostFx();
    ~PostFx();
    PostFx(const PostFx&) = delete;
    PostFx& operator=(const PostFx&) = delete;

    // Binds and clears the HDR target, (re)allocating it if the window size changed.
    void begin(int width, int height);
    // Resolves, blooms and composites to the default framebuffer.
    void end(float exposure, float bloomStrength);

private:
    void allocate(int width, int height);
    void release();

    struct Mip {
        GLuint tex;
        int w, h;
    };
    Shader down_, up_, composite_;
    GLuint emptyVao_ = 0; // the fullscreen triangle needs no vertex data
    GLuint msaaFbo_ = 0, msaaColor_ = 0, msaaDepth_ = 0;
    GLuint resolveFbo_ = 0, hdrTex_ = 0;
    GLuint bloomFbo_ = 0;
    std::vector<Mip> bloom_;
    int width_ = 0, height_ = 0;
};
