#include "PostFx.h"

#include <algorithm>
#include <stdexcept>

namespace {
constexpr int kBloomMips = 6;
constexpr float kBloomRadius = 0.005f; // tent filter reach in UV units

GLuint makeTexture(int w, int h, GLenum format, GLenum type = GL_FLOAT) {
    GLuint id;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexImage2D(GL_TEXTURE_2D, 0, format, w, h, 0, GL_RGB, type, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return id;
}

void requireComplete(const char* what) {
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        throw std::runtime_error(std::string("Incomplete framebuffer: ") + what);
}
} // namespace

PostFx::PostFx()
    : down_(shaderPath("fullscreen.vert"), shaderPath("bloom_down.frag")),
      up_(shaderPath("fullscreen.vert"), shaderPath("bloom_up.frag")),
      composite_(shaderPath("fullscreen.vert"), shaderPath("composite.frag")),
      fxaa_(shaderPath("fullscreen.vert"), shaderPath("fxaa.frag")) {
    glGenVertexArrays(1, &emptyVao_);
}

PostFx::~PostFx() {
    release();
    glDeleteVertexArrays(1, &emptyVao_);
}

void PostFx::release() {
    glDeleteFramebuffers(1, &hdrFbo_);
    glDeleteTextures(1, &hdrTex_);
    glDeleteFramebuffers(1, &ldrFbo_);
    glDeleteTextures(1, &ldrTex_);
    glDeleteFramebuffers(1, &bloomFbo_);
    for (const Mip& m : bloom_) glDeleteTextures(1, &m.tex);
    bloom_.clear();
}

void PostFx::allocate(int w, int h) {
    release();
    width_ = w;
    height_ = h;

    hdrTex_ = makeTexture(w, h, GL_RGBA16F);
    glGenFramebuffers(1, &hdrFbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, hdrFbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, hdrTex_, 0);
    requireComplete("HDR");

    ldrTex_ = makeTexture(w, h, GL_RGBA8, GL_UNSIGNED_BYTE);
    glGenFramebuffers(1, &ldrFbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, ldrFbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, ldrTex_, 0);
    requireComplete("LDR");

    int mw = w, mh = h;
    for (int i = 0; i < kBloomMips; ++i) {
        mw = std::max(1, mw / 2);
        mh = std::max(1, mh / 2);
        bloom_.push_back({makeTexture(mw, mh, GL_R11F_G11F_B10F), mw, mh});
    }
    glGenFramebuffers(1, &bloomFbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void PostFx::begin(int width, int height) {
    if (width != width_ || height != height_) allocate(width, height);
    glBindFramebuffer(GL_FRAMEBUFFER, hdrFbo_);
    glViewport(0, 0, width, height);
}

void PostFx::end(float exposure, float bloomStrength, bool fxaa) {
    glDisable(GL_DEPTH_TEST);
    glBindVertexArray(emptyVao_);
    glActiveTexture(GL_TEXTURE0);
    if (bloomStrength > 0.0f) {
        // Downsample: full-res HDR -> mip 0 -> ... -> smallest.
        glBindFramebuffer(GL_FRAMEBUFFER, bloomFbo_);
        down_.use();
        down_.set("uSrc", 0);
        GLuint src = hdrTex_;
        int srcW = width_, srcH = height_;
        for (size_t i = 0; i < bloom_.size(); ++i) {
            const Mip& m = bloom_[i];
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m.tex, 0);
            glViewport(0, 0, m.w, m.h);
            down_.set("uSrcTexel", glm::vec2(1.0f / float(srcW), 1.0f / float(srcH)));
            down_.set("uFirst", int(i == 0));
            glBindTexture(GL_TEXTURE_2D, src);
            glDrawArrays(GL_TRIANGLES, 0, 3);
            src = m.tex;
            srcW = m.w;
            srcH = m.h;
        }
        // Upsample: smallest -> ... -> mip 0, each blurred level added onto the next larger one.
        up_.use();
        up_.set("uSrc", 0);
        up_.set("uRadius", kBloomRadius);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        for (size_t i = bloom_.size() - 1; i > 0; --i) {
            const Mip& target = bloom_[i - 1];
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target.tex, 0);
            glViewport(0, 0, target.w, target.h);
            glBindTexture(GL_TEXTURE_2D, bloom_[i].tex);
            glDrawArrays(GL_TRIANGLES, 0, 3);
        }
        glDisable(GL_BLEND);
    }

    // Composite: onto the window directly, or into the LDR texture for FXAA.
    glBindFramebuffer(GL_FRAMEBUFFER, fxaa ? ldrFbo_ : 0);
    glViewport(0, 0, width_, height_);
    composite_.use();
    composite_.set("uHdr", 0);
    composite_.set("uBloom", 1);
    composite_.set("uBloomStrength", bloomStrength);
    composite_.set("uExposure", exposure);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, bloom_.front().tex);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, hdrTex_);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    if (fxaa) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        fxaa_.use();
        fxaa_.set("uLdr", 0);
        fxaa_.set("uTexel", glm::vec2(1.0f / float(width_), 1.0f / float(height_)));
        glBindTexture(GL_TEXTURE_2D, ldrTex_);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }

    glBindVertexArray(0);
    glEnable(GL_DEPTH_TEST);
}
