#pragma once
#include "Physics.h"

#include <GL/glew.h>
#include <glm/glm.hpp>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

class Shader;

// Blocky undead character made of six voxel parts (2x2 voxels per skin pixel). Each part is filled in
// layers: a skin shell, muscle, bone, and vital organs inside the bone. Parts are kinematic physics
// bodies that follow an idle animation; rounds carve through their voxels.
class Zombie {
public:
    enum Part { Head, Torso, ArmL, ArmR, LegL, LegR, PartCount };
    enum Layer : uint8_t { Empty, Skin, Muscle, Bone, Organ };

    // Empty skinPath = built-in skin. A custom skin must use the layout written by exportDefaultSkin().
    explicit Zombie(const std::string& skinPath = "");
    ~Zombie();
    Zombie(const Zombie&) = delete;
    Zombie& operator=(const Zombie&) = delete;

    void reset(Physics& physics, float time);            // reattach every part and restore every voxel
    void drive(Physics& physics, float time, float dt);  // animate attached parts (call before each physics step)
    struct Impact {
        bool hit = false;        // the segment touched at least one solid voxel
        float t = 1.0f;          // where along the segment the round stopped (1 = it kept going)
        int voxelsDestroyed = 0;
    };
    // Pushes a round along the world-space segment a->b through every part it crosses, spending energy in each
    // voxel and destroying the ones it breaks. energy is updated; 0 means the round stopped inside.
    Impact impact(const Physics& physics, const glm::vec3& a, const glm::vec3& b, float& energy);
    void draw(const Shader& shader, const Physics& physics) const;
    glm::vec3 partCenter(Part part, const Physics& physics) const;

    // Debug view: hidden layers are left out of the mesh, so stripping skin and muscle shows the skeleton.
    void setLayerVisible(Layer layer, bool visible);
    bool layerVisible(Layer layer) const { return layerVisible_[layer]; }

    // Writes the built-in skin as a PNG template to paint over. Transparent pixels glow.
    static bool exportDefaultSkin(const std::string& path);

private:
    glm::mat4 poseWorld(Part part, float time) const;
    void rebuildMesh(int part); // re-mesh one part after its voxels change
    void fillVoxels();          // every part back to its intact layers
    // Spends energy in voxel v; returns false if the round stops there.
    bool hitVoxel(int part, glm::ivec3 v, float& energy, int& destroyed);

    GLuint tex_ = 0;
    std::array<std::vector<uint8_t>, PartCount> voxels_; // Layer per voxel, x fastest, then y, then z
    std::array<std::vector<float>, PartCount> damage_;   // energy (J) each voxel has absorbed so far
    std::array<GLuint, PartCount> vaos_{}, vbos_{};
    std::array<GLsizei, PartCount> vertexCounts_{};
    std::array<bool, Organ + 1> layerVisible_{false, true, true, true, true}; // indexed by Layer; Empty never drawn
    std::array<JPH::BodyID, PartCount> bodies_{};
    std::array<bool, PartCount> attached_{};
    bool hasBodies_ = false;
};
