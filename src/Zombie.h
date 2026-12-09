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

// Blocky undead character made of ten voxel parts (2x2 voxels per skin pixel). Each part is filled in
// layers: a skin shell, muscle, a skeleton modelled bone by bone, and organs. Parts are kinematic physics
// bodies that follow an idle animation; rounds carve through their voxels and damage per-zone health. Losing a leg
// or dying turns the body into a ragdoll: the parts go dynamic, held together by joints at the neck, shoulders, elbows, hips and knees,
// each limited to an anatomical range of swing and twist.
class Zombie {
public:
    // ArmL..LegR are the upper arms and thighs; forearms and shins come last so ArmL..LegR still line up with
    // ZoneArmL..ZoneLegR.
    enum Part { Head, Torso, ArmL, ArmR, LegL, LegR, ForearmL, ForearmR, ShinL, ShinR, PartCount };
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
    // Moves and animates attached parts (call before each physics step). With walk set it heads for target:
    // walking, limping on a blacked-out leg, or crawling on its arms after it has fallen.
    void drive(Physics& physics, float time, float dt, const glm::vec3& target, bool walk);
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
        int debris = 0;          // chunks cut loose that now fly as their own physics bodies
        std::vector<BrokenVoxel> broken; // voxels the round itself broke (not hidden fragment damage), for effects
    };
    // Pushes a round along the world-space segment a->b through every part it crosses, spending energy in each
    // voxel, destroying the ones it breaks and damaging the zones it passes through. energy is updated; 0 means
    // the round stopped inside. Limbs may come off and the zombie may die. mass (kg) sets how hard the hit knocks it back.
    Impact impact(Physics& physics, const glm::vec3& a, const glm::vec3& b, float& energy, float mass);

    void draw(const Shader& shader, const Physics& physics) const;
    glm::vec3 partCenter(Part part, const Physics& physics) const;
    JPH::BodyID body(Part part) const { return bodies_[part]; }
    glm::vec3 eyePosition(const Physics& physics) const; // the glowing eye, just in front of the face
    const Health& health(Zone zone) const { return health_[zone]; }
    bool attached(Part part) const { return attached_[part]; }
    bool blackedOut(Zone zone) const { return health_[zone].hp <= 0.0f; }
    bool dead() const { return dead_; }
    bool bledOut() const { return bledOut_; } // died from bleeding rather than a hit
    bool fallen() const { return ragdoll_ || crawling_; }
    bool crawling() const { return crawling_; }
    static const char* zoneName(Zone zone);

    // Debug view: hidden layers are left out of the mesh, so stripping skin and muscle shows the skeleton.
    void setLayerVisible(Layer layer, bool visible);
    bool layerVisible(Layer layer) const { return layerVisible_[layer]; }

    // Writes the built-in skin as a PNG template to paint over. Transparent pixels glow.
    static bool exportDefaultSkin(const std::string& path);

private:
    // Damage and bleeding gathered while one round passes through, applied when it is done.
    struct HitTally {
        int destroyed = 0, fragments = 0, debris = 0;
        glm::vec3 dir{0.0f};                       // round direction in the current part's voxel space
        glm::mat4 toWorld{1.0f};                   // current part's voxel-grid corner space to world
        std::vector<BrokenVoxel> broken;
        std::array<float, ZoneCount> damage{};     // HP
        std::array<float, PartCount> energy{};     // J dumped into each part
        std::array<float, PartCount> hitRowSum{};  // where along each part the round passed (voxel rows), for cuts
        std::array<int, PartCount> hitCount{};
        std::array<glm::vec3, PartCount> hitPosSum{}; // world positions of those voxels, for where the hit lands
        std::array<float, ZoneCount> bleed{};      // internal bleeding added, HP/s
        std::array<bool, ZoneCount> skinBroken{};  // an open wound, bleeds externally
        std::array<int, ZoneCount> holeVoxels{};   // voxels blown out of each zone: bigger holes bleed more
    };

    glm::mat4 rootTransform() const;                     // standing on its feet, or lying prone when crawling
    glm::quat partRotation(int part, float time) const;  // about the part's joint: idle, walk, limp or crawl
    glm::mat4 poseWorld(Part part, float time) const;
    void stopRagdoll(Physics& physics);                  // fallen and settled: back to animated, crawling
    bool legsGone() const;                               // a leg lost, or both blacked out: it can't stand
    bool endGone(int part) const;                        // the bottom rows (foot, or an elbow or knee end) are shot away
    void joint(Physics& physics, int part);              // ragdoll joint to its parent: elbow or knee, else the torso
    void rebuildMesh(int part); // re-mesh one part after its voxels change
    // Visible faces of a voxel grid laid out like part's (its skin mapping), in part-local metres.
    std::vector<float> meshVoxels(int part, const std::vector<uint8_t>& voxels) const;
    // After a hit: pieces of the part no longer connected to the rest break off as debris (or particles if tiny).
    // The piece kept is the one still joined at the neck/shoulder/hip; anchorLost reports that end is gone.
    void splitIslands(Physics& physics, int part, HitTally& tally, const glm::vec3& push, bool& anchorLost);
    void spawnDebris(Physics& physics, int part, const std::vector<size_t>& cells, const glm::vec3& push);
    void removeDebris(Physics& physics, size_t index);
    void resetCollisionGroups();    void fillVoxels();          // every part back to its intact layers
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
    // Hit reaction to a round carrying momentum (N s) along path, shared between parts by the energy left in each
    // and turning each about its joint from where the round passed.
    void kick(Physics& physics, const glm::vec3& path, float momentum, const HitTally& tally);
    void clearKick();
    void ragdoll(Physics& physics, const glm::vec3& push); // everything still attached goes limp and falls

    GLuint tex_ = 0;
    std::array<std::vector<uint8_t>, PartCount> voxels_; // Layer per voxel, x fastest, then y, then z
    std::array<std::vector<float>, PartCount> damage_;   // energy (J) each voxel has absorbed so far
    std::array<GLuint, PartCount> vaos_{}, vbos_{};
    std::array<GLsizei, PartCount> vertexCounts_{};
    std::array<bool, Organ + 1> layerVisible_{false, true, true, true, true}; // indexed by Layer; Empty never drawn
    std::array<JPH::BodyID, PartCount> bodies_{};
    std::array<bool, PartCount> attached_{};
    std::array<Health, ZoneCount> health_{};
    struct Debris {
        int part;                     // whose skin and voxel layout it came from
        std::vector<uint8_t> voxels;  // that part's grid, holding only this chunk
        glm::vec3 offset;             // chunk centre relative to the part centre, part-local metres
        JPH::BodyID body;
        GLuint vao = 0, vbo = 0;
        GLsizei vertexCount = 0;
    };
    std::vector<Debris> debris_;
    std::array<JPH::Constraint*, PartCount> joints_{}; // ragdoll joint to the parent, per part (owned by Physics)
    JPH::Ref<JPH::GroupFilterTable> collisionGroups_; // jointed neighbours don't collide with each other
    bool hasBodies_ = false, dead_ = false, bledOut_ = false, ragdoll_ = false;
    // Locomotion: where it stands on the floor and which way it faces (+Z of the character).
    glm::vec2 rootPos_{0.0f};
    float rootYaw_ = -0.35f;
    float walkPhase_ = 0.0f;   // advances with distance covered, drives the leg/arm cycle
    bool moving_ = false, crawling_ = false;
    float fallTimer_ = 0.0f;   // seconds since it fell
    float blend_ = 1.0f;       // 0..1 from the ragdoll pose into the crawl (or standing) pose
    float blendTime_ = 1.0f;   // seconds that blend takes
    std::array<glm::mat4, PartCount> blendFrom_{};
    // Hit reactions on the animated pose: damped springs on rotation vectors (axis * angle, rad and rad/s).
    struct Spring {
        glm::vec3 angle{0.0f}, rate{0.0f};
        void step(float dt);
    };
    Spring lean_;                          // the upper body about the hips
    std::array<Spring, PartCount> flinch_; // each part about its own joint
    glm::vec2 shove_{0.0f};                // m/s along the floor, fading
    float stagger_ = 0.0f;                 // seconds left before it walks or crawls on again
    std::mt19937 rng_{1234}; // fixed seed keeps screenshots reproducible
};
