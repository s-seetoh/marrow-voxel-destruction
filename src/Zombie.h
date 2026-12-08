#pragma once
#include "Physics.h"

#include <GL/glew.h>
#include <glm/glm.hpp>
#include <array>
#include <random>
#include <string>

class Shader;

// Blocky undead character made of six boxes. Attached parts are kinematic bodies that follow an idle
// animation; a hit part becomes a dynamic rigid body and falls off.
class Zombie {
public:
    enum Part { Head, Torso, ArmL, ArmR, LegL, LegR, PartCount };

    // Empty skinPath = built-in skin. A custom skin must use the layout written by exportDefaultSkin().
    explicit Zombie(const std::string& skinPath = "");
    ~Zombie();
    Zombie(const Zombie&) = delete;
    Zombie& operator=(const Zombie&) = delete;

    void reset(Physics& physics, float time);            // reattach every part
    void drive(Physics& physics, float time, float dt);  // animate attached parts (call before each physics step)
    bool hit(Physics& physics, JPH::BodyID body, const glm::vec3& dir); // false if the body isn't ours
    void draw(const Shader& shader, const Physics& physics) const;
    glm::vec3 partCenter(Part part, const Physics& physics) const;

    // Writes the built-in skin as a PNG template to paint over. Transparent pixels glow.
    static bool exportDefaultSkin(const std::string& path);

private:
    glm::mat4 poseWorld(Part part, float time) const;

    GLuint vao_ = 0, vbo_ = 0, tex_ = 0;
    std::array<JPH::BodyID, PartCount> bodies_{};
    std::array<bool, PartCount> attached_{};
    bool hasBodies_ = false;
    std::mt19937 rng_{1234}; // fixed seed keeps screenshots reproducible
};
