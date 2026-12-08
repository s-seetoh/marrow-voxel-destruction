#pragma once
#include "Physics.h"

#include <Jolt/Physics/Collision/GroupFilterTable.h>

#include <GL/glew.h>
#include <glm/glm.hpp>
#include <array>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

class Shader;

// Blocky undead character made of six voxel parts (2x2 voxels per skin pixel). Each part is filled in
// layers: a skin shell, muscle, a skeleton modelled bone by bone, and organs. Parts are kinematic physics
// bodies that follow an idle animation; rounds carve through their voxels and damage per-zone health. Losing a leg
// or dying turns the body into a ragdoll: the parts go dynamic, held together by ball joints at neck, shoulders, hips.
class Zombie {
public:
    enum Part { Head, Torso, ArmL, ArmR, LegL, LegR, PartCount };
    enum Layer : uint8_t { Empty, Skin, Muscle, Bone, Organ };
    // Health zones. The torso is split into thorax (upper half) and stomach (lower half).
    enum Zone { ZoneHead, ZoneThorax, ZoneStomach, ZoneArmL, ZoneArmR, ZoneLegL, ZoneLegR, ZoneCount };
    struct Health {
        float hp, maxHp;
        float bleedInternal = 0.0f, bleedExternal = 0.0f; // HP lost per second
    };

    // Empty skinPath = built-in skin. A custom skin must use the layout written by exportDefaultSkin().
    explicit Zombie(const std::string& skinPath = "");
    ~Zombie();
    Zombie(const Zombie&) = delete;
    Zombie& operator=(const Zombie&) = delete;

    void reset(Physics& physics, float time);            // reattach every part, restore every voxel, full health
    void drive(Physics& physics, float time, float dt);  // animate attached parts (call before each physics step)
    void bleed(Physics& physics, float dt);              // drain health from open wounds and internal bleeding

    struct BrokenVoxel {
        glm::vec3 pos; // world-space centre
        Layer layer;
    };
    struct Impact {
        bool hit = false;        // the segment touched at least one solid voxel
        float t = 1.0f;          // where along the segment the round stopped (1 = it kept going)
        int voxelsDestroyed = 0;
        int fragments = 0;       // bone and bullet fragments thrown off by bone hits
        std::vector<BrokenVoxel> broken; // voxels the round itself broke (not hidden fragment damage), for effects
    };
    // Pushes a round along the world-space segment a->b through every part it crosses, spending energy in each
    // voxel, destroying the ones it breaks and damaging the zones it passes through. energy is updated; 0 means
    // the round stopped inside. Limbs may come off and the zombie may die.
    Impact impact(Physics& physics, const glm::vec3& a, const glm::vec3& b, float& energy);

    void draw(const Shader& shader, const Physics& physics) const;
    glm::vec3 partCenter(Part part, const Physics& physics) const;
    const Health& health(Zone zone) const { return health_[zone]; }
    bool attached(Part part) const { return attached_[part]; }
    bool blackedOut(Zone zone) const { return health_[zone].hp <= 0.0f; }
    bool dead() const { return dead_; }
    bool bledOut() const { return bledOut_; } // died from bleeding rather than a hit
    bool fallen() const { return ragdoll_; }
    static const char* zoneName(Zone zone);

    // Debug view: hidden layers are left out of the mesh, so stripping skin and muscle shows the skeleton.
    void setLayerVisible(Layer layer, bool visible);
    bool layerVisible(Layer layer) const { return layerVisible_[layer]; }

    // Writes the built-in skin as a PNG template to paint over. Transparent pixels glow.
    static bool exportDefaultSkin(const std::string& path);

private:
    // Damage and bleeding gathered while one round passes through, applied when it is done.
    struct HitTally {
        int destroyed = 0, fragments = 0;
        glm::vec3 dir{0.0f};                       // round direction in the current part's voxel space
        glm::mat4 toWorld{1.0f};                   // current part's voxel-grid corner space to world
        std::vector<BrokenVoxel> broken;
        std::array<float, ZoneCount> damage{};     // HP
        std::array<float, ZoneCount> bleed{};      // internal bleeding added, HP/s
        std::array<bool, ZoneCount> skinBroken{};  // an open wound, bleeds externally
    };

    glm::mat4 poseWorld(Part part, float time) const;
    void rebuildMesh(int part); // re-mesh one part after its voxels change
    void fillVoxels();          // every part back to its intact layers
    // Spends energy in voxel v; returns false if the round stops there. Fragments don't throw more fragments.
    bool hitVoxel(int part, glm::ivec3 v, float& energy, HitTally& tally, bool fragment);
    void throwFragments(int part, glm::ivec3 from, float deposit, HitTally& tally);
    bool boneSevered(int part) const;  // some stretch of the limb has no bone left
    void detach(Physics& physics, int part, const glm::vec3& push);
    // Head and thorax: reaching 0, from a hit or from bleeding, kills. Any other part at 0 is blacked out: what it
    // can't absorb spreads evenly over every part that still has health (half of it; see kSpillFraction).
    void takeDamage(Physics& physics, Zone zone, float hp, bool bleeding);
    bool lost(int zone) const { return zone >= ZoneArmL && !attached_[zone - 1]; } // limb shot off
    void die(Physics& physics);
    void ragdoll(Physics& physics, const glm::vec3& push); // everything still attached goes limp and falls
    glm::vec3 pivotWorld(int part, const Physics& physics) const; // the joint a part hangs from (neck, shoulder, hip)

    GLuint tex_ = 0;
    std::array<std::vector<uint8_t>, PartCount> voxels_; // Layer per voxel, x fastest, then y, then z
    std::array<std::vector<float>, PartCount> damage_;   // energy (J) each voxel has absorbed so far
    std::array<GLuint, PartCount> vaos_{}, vbos_{};
    std::array<GLsizei, PartCount> vertexCounts_{};
    std::array<bool, Organ + 1> layerVisible_{false, true, true, true, true}; // indexed by Layer; Empty never drawn
    std::array<JPH::BodyID, PartCount> bodies_{};
    std::array<bool, PartCount> attached_{};
    std::array<Health, ZoneCount> health_{};
    std::array<JPH::Constraint*, PartCount> joints_{}; // ragdoll joint to the torso, per part (owned by Physics)
    JPH::Ref<JPH::GroupFilterTable> collisionGroups_; // jointed neighbours don't collide with each other
    bool hasBodies_ = false, dead_ = false, bledOut_ = false, ragdoll_ = false;
    std::mt19937 rng_{1234}; // fixed seed keeps screenshots reproducible
};
