#include "Particles.h"
#include "Ballistics.h"
#include "Shader.h"

#include <algorithm>
#include <cmath>

namespace {
constexpr glm::vec3 kGravity(0.0f, -9.81f, 0.0f);
constexpr size_t kMaxParticles = 6000;

// Linear albedo + roughness (as the voxel layer look) and emitted light, per kind.
struct Look {
    glm::vec4 albedoRoughness;
    glm::vec3 glow;
};
const Look kLooks[] = {
    {{0.22f, 0.01f, 0.02f, 0.25f}, {0, 0, 0}},     // Blood: dark, wet
    {{0.72f, 0.66f, 0.55f, 0.6f}, {0, 0, 0}},      // Chip: bone
    {{0.0f, 0.0f, 0.0f, 1.0f}, {6.0f, 2.0f, 0.3f}}, // Spark: orange, not white-hot after tone mapping
    {{0.0f, 0.0f, 0.0f, 1.0f}, {5.0f, 2.2f, 0.4f}}, // Flash
    {{0.45f, 0.43f, 0.40f, 1.0f}, {0, 0, 0}},      // Dust
};
} // namespace

Particles::Particles(GLuint cubeVbo) {
    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &instanceVbo_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, cubeVbo);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);

    glBindBuffer(GL_ARRAY_BUFFER, instanceVbo_);
    const GLsizei stride = 11 * sizeof(float);
    glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, stride, (void*)0);                   // position, size
    glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, stride, (void*)(4 * sizeof(float))); // look
    glVertexAttribPointer(5, 3, GL_FLOAT, GL_FALSE, stride, (void*)(8 * sizeof(float))); // glow
    for (GLuint a : {3u, 4u, 5u}) {
        glEnableVertexAttribArray(a);
        glVertexAttribDivisor(a, 1);
    }
    glBindVertexArray(0);
}

Particles::~Particles() {
    glDeleteBuffers(1, &instanceVbo_);
    glDeleteVertexArrays(1, &vao_);
}

glm::vec3 Particles::randomDir() {
    const float z = rand(-1.0f, 1.0f), a = rand(0.0f, 6.2831853f), r = std::sqrt(1.0f - z * z);
    return {r * std::cos(a), r * std::sin(a), z};
}

void Particles::spawn(Kind kind, const glm::vec3& pos, const glm::vec3& vel, float life, float size) {
    if (particles_.size() < kMaxParticles) particles_.push_back({pos, vel, life, life, size, kind});
}

void Particles::muzzle(const glm::vec3& pos, const glm::vec3& dir) {
    // The muzzle is only 30 cm from the eye, so the flash must be tiny to read as a flash rather than a wall.
    for (int i = 0; i < 6; ++i)
        spawn(Flash, pos + dir * rand(0.0f, 0.05f), dir * rand(2.0f, 6.0f) + randomDir() * 0.6f, rand(0.04f, 0.07f), rand(0.003f, 0.007f));
    for (int i = 0; i < 5; ++i)
        spawn(Spark, pos, glm::normalize(dir + randomDir() * 0.35f) * rand(6.0f, 12.0f), rand(0.15f, 0.3f), 0.006f);
}

// Blood sprays both out of the exit side and back out of the entry wound; more energy, faster and wider.
void Particles::flesh(const glm::vec3& pos, const glm::vec3& dir, float energy) {
    const float speed = 0.8f + std::sqrt(energy) * 0.04f;
    const glm::vec3 spray = rand(0.0f, 1.0f) < 0.3f ? -dir : dir;
    spawn(Blood, pos, (spray + randomDir() * 0.7f) * speed * rand(0.4f, 1.2f) + glm::vec3(0, 0.5f, 0), rand(4.0f, 7.0f),
          rand(0.018f, 0.032f)); // about voxel-sized, to match the blocky look
}

void Particles::bone(const glm::vec3& pos, const glm::vec3& dir, float energy) {
    const float speed = 1.0f + std::sqrt(energy) * 0.05f;
    spawn(Chip, pos, (dir + randomDir() * 0.9f) * speed * rand(0.5f, 1.2f) + glm::vec3(0, 1.0f, 0), rand(3.0f, 5.0f),
          rand(0.02f, 0.034f));
}

void Particles::floorHit(const glm::vec3& pos, const glm::vec3& dir) {
    const glm::vec3 bounce = glm::normalize(glm::vec3(dir.x, std::abs(dir.y), dir.z));
    for (int i = 0; i < 8; ++i)
        spawn(Dust, pos, (bounce * 0.6f + randomDir() * 0.5f) * rand(0.3f, 1.2f) + glm::vec3(0, 0.4f, 0), rand(0.6f, 1.2f),
              rand(0.015f, 0.03f));
    for (int i = 0; i < 6; ++i)
        spawn(Spark, pos, glm::normalize(bounce + randomDir() * 0.6f) * rand(3.0f, 8.0f), rand(0.15f, 0.35f), 0.006f);
}

void Particles::update(float dt) {
    for (size_t i = 0; i < particles_.size();) {
        Particle& p = particles_[i];
        p.life -= dt;
        if (p.life <= 0.0f) {
            p = particles_.back(); // order doesn't matter, so swap-remove
            particles_.pop_back();
            continue;
        }
        ++i;
        if (p.stuck) continue;
        if (p.kind == Dust) {
            p.vel *= std::max(0.0f, 1.0f - 4.0f * dt); // air drag; dust drifts and settles slowly
            p.vel.y -= 0.3f * dt;
        } else if (p.kind != Flash) {
            p.vel += kGravity * dt;
        }
        p.pos += p.vel * dt;

        const float bottom = kFloorTop + p.size * 0.5f;
        if (p.pos.y < bottom && std::abs(p.pos.x) <= kFloorHalf && std::abs(p.pos.z) <= kFloorHalf) {
            p.pos.y = bottom;
            if (p.kind == Blood) { // splat: stays where it lands
                p.stuck = true;
                p.vel = glm::vec3(0.0f);
            } else {
                p.vel.y = -p.vel.y * (p.kind == Chip ? 0.35f : 0.2f);
                p.vel.x *= 0.6f;
                p.vel.z *= 0.6f;
            }
        }
    }
}

void Particles::collectLights(std::vector<glm::vec4>& posRadius, std::vector<glm::vec3>& colour, size_t max) const {
    for (const Particle& p : particles_) {
        if (posRadius.size() >= max) return;
        if (p.kind != Flash && p.kind != Spark) continue;
        const float fade = p.kind == Flash ? p.life / p.maxLife : std::min(1.0f, p.life / 0.2f);
        posRadius.push_back(glm::vec4(p.pos, p.kind == Flash ? 2.5f : 0.6f));
        colour.push_back(kLooks[p.kind].glow * (p.kind == Flash ? 0.4f : 0.08f) * fade);
    }
}

void Particles::draw(const Shader& shader) {
    if (particles_.empty()) return;
    instances_.clear();
    for (const Particle& p : particles_) {
        // Shrink away at the end of life instead of popping out; flashes shrink over their whole short life.
        const float fade = p.kind == Flash ? p.life / p.maxLife : std::min(1.0f, p.life / 0.4f);
        const Look& look = kLooks[p.kind];
        instances_.insert(instances_.end(), {p.pos.x, p.pos.y, p.pos.z, p.size * fade, look.albedoRoughness.r,
                                             look.albedoRoughness.g, look.albedoRoughness.b, look.albedoRoughness.a,
                                             look.glow.r, look.glow.g, look.glow.b});
    }
    glBindBuffer(GL_ARRAY_BUFFER, instanceVbo_);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(instances_.size() * sizeof(float)), instances_.data(), GL_STREAM_DRAW);
    shader.set("uInstanced", 1);
    glBindVertexArray(vao_);
    glDrawArraysInstanced(GL_TRIANGLES, 0, 36, GLsizei(particles_.size()));
    glBindVertexArray(0);
    shader.set("uInstanced", 0);
}
