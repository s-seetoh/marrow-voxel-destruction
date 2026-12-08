#pragma once
#include <GL/glew.h>
#include <glm/glm.hpp>
#include <random>
#include <vector>

class Shader;

// Small voxel cubes for hit effects, simulated on the CPU and drawn in one instanced call with the lit shader,
// so they get PBR shading and receive shadows. Blood sticks to the floor, bone chips bounce, sparks glow.
class Particles {
public:
    // cubeVbo: a unit cube, 36 vertices of position 3 + normal 3 floats (shared with the floor; not owned).
    explicit Particles(GLuint cubeVbo);
    ~Particles();
    Particles(const Particles&) = delete;
    Particles& operator=(const Particles&) = delete;

    void muzzle(const glm::vec3& pos, const glm::vec3& dir);                    // flash and sparks
    void flesh(const glm::vec3& pos, const glm::vec3& dir, float energy);       // blood spray
    void bone(const glm::vec3& pos, const glm::vec3& dir, float energy);        // bone chips
    void floorHit(const glm::vec3& pos, const glm::vec3& dir);                  // dust and sparks

    void update(float dt);
    void draw(const Shader& shader); // expects the G-buffer shader in use
    // Point lights for the deferred renderer: every flash and spark particle lights its surroundings.
    void collectLights(std::vector<glm::vec4>& posRadius, std::vector<glm::vec3>& colour, size_t max) const;
    int count() const { return int(particles_.size()); }
    void clear() { particles_.clear(); }

private:
    enum Kind { Blood, Chip, Spark, Flash, Dust };
    struct Particle {
        glm::vec3 pos, vel;
        float life, maxLife, size;
        Kind kind;
        bool stuck = false; // blood that has landed
    };
    void spawn(Kind kind, const glm::vec3& pos, const glm::vec3& vel, float life, float size);
    glm::vec3 randomDir(); // uniform on the unit sphere
    float rand(float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(rng_); }

    std::vector<Particle> particles_;
    std::vector<float> instances_; // per instance: position 3, size 1, look 4, glow 3
    GLuint vao_ = 0, instanceVbo_ = 0;
    std::mt19937 rng_{99}; // fixed seed keeps screenshots reproducible
};
