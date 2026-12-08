#pragma once
#include "Physics.h"

#include <GL/glew.h>
#include <glm/glm.hpp>
#include <array>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

class Shader;

// Blocky undead character made of six voxel parts (2x2 voxels per skin pixel). Each part is filled in
// layers: a skin shell, muscle, bone, and vital organs inside the bone. Attached parts are kinematic
// bodies that follow an idle animation; a hit part becomes a dynamic rigid body and falls off.
class Zombie {
public:
    enum Part { Head, Torso, ArmL, ArmR, LegL, LegR, PartCount };
    enum Layer : uint8_t { Empty, Skin, Muscle, Bone, Organ };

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

    // Debug view: hide the front half of every part to show the layers inside.
    void setCutaway(bool on);
    bool cutaway() const { return cutaway_; }

    // Writes the built-in skin as a PNG template to paint over. Transparent pixels glow.
    static bool exportDefaultSkin(const std::string& path);

private:
    glm::mat4 poseWorld(Part part, float time) const;
    void rebuildMesh(int part); // re-mesh one part after its voxels change

    GLuint tex_ = 0;
    std::array<std::vector<uint8_t>, PartCount> voxels_; // Layer per voxel, x fastest, then y, then z
    std::array<GLuint, PartCount> vaos_{}, vbos_{};
    std::array<GLsizei, PartCount> vertexCounts_{};
    bool cutaway_ = false;
    std::array<JPH::BodyID, PartCount> bodies_{};
    std::array<bool, PartCount> attached_{};
    bool hasBodies_ = false;
    std::mt19937 rng_{1234}; // fixed seed keeps screenshots reproducible
};
