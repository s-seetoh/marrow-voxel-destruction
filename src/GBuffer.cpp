#include "GBuffer.h"

#include <stdexcept>

GBuffer::GBuffer() { glGenVertexArrays(1, &emptyVao_); }

GBuffer::~GBuffer() {
    release();
    glDeleteVertexArrays(1, &emptyVao_);
}

void GBuffer::release() {
    glDeleteFramebuffers(1, &fbo_);
    glDeleteTextures(4, textures_);
    fbo_ = 0;
    for (GLuint& t : textures_) t = 0;
}

void GBuffer::allocate(int w, int h) {
    release();
    width_ = w;
    height_ = h;
    glGenFramebuffers(1, &fbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glGenTextures(4, textures_);
    for (int i = 0; i < 4; ++i) {
        const bool depth = i == 3;
        glBindTexture(GL_TEXTURE_2D, textures_[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, depth ? GL_DEPTH_COMPONENT32F : GL_RGBA16F, w, h, 0,
                     depth ? GL_DEPTH_COMPONENT : GL_RGBA, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); // one texel per pixel, never blended
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, depth ? GL_DEPTH_ATTACHMENT : GL_COLOR_ATTACHMENT0 + i, GL_TEXTURE_2D,
                               textures_[i], 0);
    }
    const GLenum targets[3] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT2};
    glDrawBuffers(3, targets);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        throw std::runtime_error("Incomplete framebuffer: G-buffer");
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void GBuffer::begin(int width, int height) {
    if (width != width_ || height != height_) allocate(width, height);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glViewport(0, 0, width, height);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void GBuffer::bind(int firstUnit) const {
    for (int i = 0; i < 4; ++i) {
        glActiveTexture(GL_TEXTURE0 + firstUnit + i);
        glBindTexture(GL_TEXTURE_2D, textures_[i]);
    }
    glActiveTexture(GL_TEXTURE0);
}

void GBuffer::drawFullscreen() const {
    glDisable(GL_DEPTH_TEST);
    glBindVertexArray(emptyVao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glEnable(GL_DEPTH_TEST);
}
