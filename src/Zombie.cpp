#include "Zombie.h"
#include "Shader.h"

#include <glm/gtc/matrix_transform.hpp>
#include <stb_image.h>
#include <stb_image_write.h>

#include <algorithm>
#include <climits>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace {

constexpr float kPx = 1.0f / 16.0f; // one skin pixel in world units; the character is 32 px tall
constexpr int kAtlasW = 48, kAtlasH = 68;
constexpr int kVoxPerPx = 2;               // voxels along each skin pixel edge
constexpr float kVox = kPx / kVoxPerPx;      // one voxel in world units

enum Face { Front, Back, Left, Right, Top, Bottom, FaceCount };

struct PartDef {
    glm::ivec3 size;  // pixels (w, h, d)
    glm::vec3 center; // pixels, character space (y up, +Z forward)
    glm::vec3 pivot;  // joint the part rotates around
    int atlasRow;     // each part owns one horizontal strip of the skin
    // An arm is split at the elbow but keeps one whole-arm skin strip (and skeleton): skin is the size that
    // strip is laid out for, skinY the pixel row where this part's side faces start in it.
    glm::ivec3 skin;
    int skinY;
};

const PartDef kParts[Zombie::PartCount] = {
    {{8, 8, 8}, {0, 28, 0}, {0, 24, 0}, 0, {8, 8, 8}, 0},      // Head
    {{8, 12, 4}, {0, 18, 0}, {0, 12, 0}, 8, {8, 12, 4}, 0},    // Torso
    {{4, 6, 4}, {-6, 21, 0}, {-6, 22, 0}, 20, {4, 12, 4}, 0},  // ArmL (upper arm)
    {{4, 6, 4}, {6, 21, 0}, {6, 22, 0}, 32, {4, 12, 4}, 0},    // ArmR
    {{4, 6, 4}, {-2, 9, 0}, {-2, 12, 0}, 44, {4, 12, 4}, 0},   // LegL (thigh)
    {{4, 6, 4}, {2, 9, 0}, {2, 12, 0}, 56, {4, 12, 4}, 0},     // LegR
    {{4, 6, 4}, {-6, 15, 0}, {-6, 18, 0}, 20, {4, 12, 4}, 6},  // ForearmL, hinged at the elbow
    {{4, 6, 4}, {6, 15, 0}, {6, 18, 0}, 32, {4, 12, 4}, 6},    // ForearmR
    {{4, 6, 4}, {-2, 3, 0}, {-2, 6, 0}, 44, {4, 12, 4}, 6},    // ShinL, hinged at the knee
    {{4, 6, 4}, {2, 3, 0}, {2, 6, 0}, 56, {4, 12, 4}, 6},      // ShinR
};
// The upper arm or thigh a forearm or shin hangs from (and whose health zone it shares); else the part itself.
int limbOf(int p) {
    switch (p) {
    case Zombie::ForearmL: return Zombie::ArmL;
    case Zombie::ForearmR: return Zombie::ArmR;
    case Zombie::ShinL: return Zombie::LegL;
    case Zombie::ShinR: return Zombie::LegR;
    default: return p;
    }
}
bool isLower(int p) { return limbOf(p) != p; } // forearm or shin
int lowerOf(int p) { return p == Zombie::ArmL ? Zombie::ForearmL : p == Zombie::ArmR ? Zombie::ForearmR : p == Zombie::LegL ? Zombie::ShinL : Zombie::ShinR; }
bool isLegPart(int p) { return limbOf(p) == Zombie::LegL || limbOf(p) == Zombie::LegR; }

// Faces sit side by side in a part's strip: front, back, left, right, top, bottom.
glm::ivec2 faceSize(Face f, glm::ivec3 s) {
    if (f == Front || f == Back) return {s.x, s.y};
    if (f == Left || f == Right) return {s.z, s.y};
    return {s.x, s.z};
}
int faceOffset(Face f, glm::ivec3 s) {
    const int offsets[] = {0, s.x, 2 * s.x, 2 * s.x + s.z, 2 * s.x + 2 * s.z, 3 * s.x + 2 * s.z};
    return offsets[f];
}

// ---- Built-in skin ---------------------------------------------------------------------------

using C = glm::vec3;
const C SKIN(122, 110, 140), SKIN_D(94, 82, 112), HAIR(48, 38, 54), SHIRT(140, 62, 40), SHIRT_D(100, 44, 30),
    PANTS(74, 78, 46), PANTS_D(54, 58, 34), BOOT(42, 36, 32), BONE(214, 206, 186), WOUND(110, 24, 30),
    SOCKET(28, 22, 34), GLOW(110, 255, 200), BANDAGE(204, 194, 168);

struct Px {
    C c;
    bool glow = false;
};

// x right, y down, as seen looking at the face from outside.
Px paint(int part, Face f, int x, int y) {
    switch (part) {
    case Zombie::Head:
        if (f == Top) return {(x + y) % 5 == 0 ? SKIN_D : HAIR};
        if (f == Bottom) return {SKIN_D};
        if (f == Back) return {y < 4 || (y == 4 && x % 2 == 0) ? HAIR : SKIN};
        if (f == Left || f == Right) return {y < 2 || (y == 2 && x % 3 == 0) ? HAIR : SKIN};
        if (y == 0 || (y == 1 && (x == 0 || x == 7))) return {HAIR};
        if (y == 2 && (x == 1 || x == 2 || x == 5 || x == 6)) return {SKIN_D}; // brows
        if (y == 3 && (x == 1 || x == 2)) return {GLOW, true};                 // the one eye that still works
        if (y == 3 && (x == 5 || x == 6)) return {SOCKET};                     // empty socket
        if (y == 4 && (x == 3 || x == 4)) return {SKIN_D};                     // nose
        if ((x == 6 && y == 4) || (x == 7 && y == 5)) return {WOUND};         // cheek gash
        if (y == 6 && x >= 2 && x <= 5) return {x % 2 == 0 ? BONE : SOCKET}; // broken teeth
        return {SKIN};

    case Zombie::Torso:
        if (f == Top) return {x >= 3 && x <= 4 && y >= 1 && y <= 2 ? SKIN : SHIRT};
        if (f == Bottom) return {PANTS};
        if (y == 11) return {x % 2 == 0 ? SKIN : SHIRT_D}; // frayed hem
        if (f == Front) {
            if (y == 0 && (x == 3 || x == 4)) return {SKIN};
            if (x >= 2 && x <= 4 && y >= 6 && y <= 9) return {y % 2 == 0 ? BONE : SOCKET}; // ribs through the tear
            if (x >= 1 && x <= 5 && y >= 5 && y <= 10) return {WOUND};
        }
        if (f == Back && (x == y - 3 || x == y - 2)) return {SKIN}; // slash across the back
        return {SHIRT};

    case Zombie::ArmL:
    case Zombie::ArmR:
        if (f == Top) return {SHIRT};
        if (f == Bottom) return {SKIN_D};
        if (y < 4) return {SHIRT};
        if (y == 4) return {x % 2 == 0 ? SHIRT_D : SKIN}; // torn sleeve
        if (part == Zombie::ArmR && y >= 7 && y <= 9) return {y == 8 ? BANDAGE * 0.8f : BANDAGE};
        if (part == Zombie::ArmL && f == Front && y == 6 && (x == 1 || x == 2)) return {WOUND};
        if (y >= 10) return {SKIN_D}; // hands
        return {SKIN};

    default: // legs
        if (f == Top) return {PANTS};
        if (f == Bottom || y >= 10) return {BOOT};
        if (y == 9) return {x % 2 == 0 ? SKIN : PANTS_D}; // ripped cuffs
        if (part == Zombie::LegL && f == Front && y >= 4 && y <= 5 && x >= 1 && x <= 2) return {SKIN};
        if (y == 0) return {PANTS_D};
        return {PANTS};
    }
}

std::vector<uint8_t> makeDefaultSkin() {
    std::vector<uint8_t> rgba(kAtlasW * kAtlasH * 4, 0);
    for (int p = 0; p < Zombie::PartCount; ++p) {
        if (isLower(p)) continue; // painted with its upper arm's or thigh's strip
        const PartDef& def = kParts[p];
        for (int f = 0; f < FaceCount; ++f) {
            const glm::ivec2 fs = faceSize(Face(f), def.skin);
            for (int y = 0; y < fs.y; ++y)
                for (int x = 0; x < fs.x; ++x) {
                    const Px px = paint(p, Face(f), x, y);
                    // Per-pixel brightness jitter so flat colours read as grime.
                    uint32_t h = uint32_t(x * 73856093) ^ uint32_t(y * 19349663) ^ uint32_t((p * 8 + f) * 83492791);
                    h = (h ^ (h >> 13)) * 0x5bd1e995u;
                    const float jitter = px.glow ? 1.0f : 0.88f + 0.2f * float((h >> 8) & 255) / 255.0f;
                    const glm::vec3 c = glm::clamp(px.c * jitter, 0.0f, 255.0f);
                    uint8_t* out = &rgba[((def.atlasRow + y) * kAtlasW + faceOffset(Face(f), def.skin) + x) * 4];
                    out[0] = uint8_t(c.r);
                    out[1] = uint8_t(c.g);
                    out[2] = uint8_t(c.b);
                    out[3] = px.glow ? 0 : 255;
                }
        }
    }
    return rgba;
}

// ---- Mesh ------------------------------------------------------------------------------------

struct FaceBasis {
    glm::vec3 n, r, u; // outward normal, right and up as seen from outside
    int nAxis, rAxis, uAxis;
};
const FaceBasis kBasis[FaceCount] = {
    {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}, 2, 0, 1},   // Front
    {{0, 0, -1}, {-1, 0, 0}, {0, 1, 0}, 2, 0, 1}, // Back
    {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}, 0, 2, 1},  // Left
    {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}, 0, 2, 1},  // Right
    {{0, 1, 0}, {1, 0, 0}, {0, 0, -1}, 1, 0, 2},  // Top
    {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}, 1, 0, 2},  // Bottom
};

// ---- Voxels ----------------------------------------------------------------------------------

glm::ivec3 voxelDims(int part) { return kParts[part].size * kVoxPerPx; }
size_t voxelIndex(glm::ivec3 v, glm::ivec3 dims) { return (size_t(v.z) * dims.y + v.y) * dims.x + v.x; }

// Which layer fills voxel v of a part: a skin shell, a blocky skeleton modelled bone by bone, organs, and
// muscle everywhere else. Coordinates are voxels with y up and +Z the front (the face, the chest, the toes);
// limbs run from the hand or foot at y = 0 to the shoulder or hip at the top.
uint8_t layerAt(int part, glm::ivec3 v) {
    const PartDef& def = kParts[part];
    const glm::ivec3 outer = voxelDims(part) - 1 - v;
    if (std::min({v.x, v.y, v.z, outer.x, outer.y, outer.z}) == 0) return Zombie::Skin; // the elbow ends get skin too
    // Half an arm is laid out as its stretch of the whole arm.
    const glm::ivec3 dims = def.skin * kVoxPerPx;
    v.y += (def.skin.y - def.size.y - def.skinY) * kVoxPerPx;
    const int x = v.x, y = v.y, z = v.z;
    const glm::ivec3 hi = dims - 1 - v;
    const int depth = std::min({x, y, z, hi.x, hi.y, hi.z});   // voxels to the nearest surface
    const int ring = std::min({x, z, hi.x, hi.z});             // same, ignoring top and bottom
    auto in = [](int a, int lo, int hi) { return a >= lo && a <= hi; };
    constexpr uint8_t M = Zombie::Muscle, B = Zombie::Bone, O = Zombie::Organ, E = Zombie::Empty;

    switch (part) {
    case Zombie::Head: { // 16 x 16 x 16
        if (in(x, 7, 8) && in(z, 5, 6) && in(y, 1, 5)) return y % 2 ? B : M; // neck vertebrae
        const bool leftEye = in(x, 2, 5), rightEye = in(x, 10, 13);
        if (in(y, 8, 9) && (leftEye || rightEye) && in(z, 12, 14))
            return leftEye && z <= 13 ? O : E; // the working eyeball; the other socket is empty
        if (y == 6 && depth >= 2) return B;    // skull base
        if (y >= 6) return depth == 1 ? M : depth == 2 ? B : O; // scalp, cranium, brain
        if (in(y, 2, 3) && z == 13 && in(x, 4, 11)) return B;   // teeth
        if (in(y, 1, 2) && ring == 2 && z >= 7) return B;       // jaw
        return M;
    }
    case Zombie::Torso: { // 16 x 24 x 8
        if (in(x, 7, 8) && in(z, 1, 2) && in(y, 1, 22)) return y % 3 ? B : M; // spine: vertebrae with discs
        if (y == 22 && z >= 5 && in(x, 2, 13)) return B;                      // collarbones
        if (in(y, 15, 20) && z == 1 && (in(x, 2, 5) || in(x, 10, 13))) return B; // shoulder blades
        if (in(y, 12, 20) && in(x, 7, 8) && z == 6) return B;                // sternum
        if (in(y, 12, 20) && y % 2 == 0 && ring == 1) return B;              // ribs, muscle between them
        if (in(y, 1, 4) && ring == 1) return B;                              // pelvis
        if (ring >= 2 && (in(y, 12, 20) || in(y, 1, 10))) return O;          // heart and lungs; gut
        return M;
    }
    default: { // arms and legs, 8 x 24 x 8
        const bool leg = isLegPart(part);
        if (in(y, 21, 22) && in(x, 2, 5) && in(z, 2, 5)) return B;             // ball joint
        if (in(y, 13, 20) && in(x, 3, 4) && in(z, 3, 4)) return B;             // upper arm / thigh bone
        if (in(y, 11, 12) && in(x, 2, 5) && in(z, 3, 4)) return B;             // elbow / knee
        if (leg && in(y, 11, 12) && z == 6 && in(x, 3, 4)) return B;           // kneecap
        if (in(y, 4, 10) && in(z, 3, 4) && (x == 2 || x == 5)) return B;       // two forearm / shin bones
        if (y == 3 && in(x, 2, 5) && in(z, 2, 5)) return B;                    // wrist / ankle
        if (in(y, 1, 2) && x % 2 == 0 && in(x, 2, 6) && (leg ? in(z, 2, 6) : in(z, 3, 4))) return B; // fingers / toes
        return M;
    }
    }
}
// Linear albedo (rgb) and roughness (a) of each layer where a cut exposes it. a = 0 means "use the skin texture".
const glm::vec4 kLayerLook[] = {
    {0.0f, 0.0f, 0.0f, 0.0f},     // Empty
    {0.30f, 0.20f, 0.24f, 0.7f},  // Skin, seen from a cut edge
    {0.32f, 0.03f, 0.04f, 0.35f}, // Muscle: wet dark red
    {0.72f, 0.66f, 0.55f, 0.6f},  // Bone
    {0.50f, 0.14f, 0.24f, 0.25f}, // Organ: glossy pink
};

constexpr int kVertexFloats = 12; // position 3, normal 3, uv 2, layer look 4
constexpr size_t kMinDebrisVoxels = 4; // smaller loose bits become particles instead of physics bodies
constexpr size_t kMaxDebris = 48;      // oldest chunk goes first
constexpr uint32_t kDebrisGroup = Zombie::PartCount; // collision subgroup shared by all debris

// One VAO per voxel mesh, with the vertex layout meshVoxels() writes.
void makeVoxelVao(GLuint& vao, GLuint& vbo) {
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    const GLsizei stride = kVertexFloats * sizeof(float);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (void*)0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (void*)(3 * sizeof(float)));
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, (void*)(6 * sizeof(float)));
    glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, stride, (void*)(8 * sizeof(float)));
    for (GLuint i = 0; i < 4; ++i) glEnableVertexAttribArray(i);
    glBindVertexArray(0);
}
// How each layer takes a round. Passing one voxel costs max(minLoss, energy * drag): a floor for slow rounds,
// plus drag so fast, heavy rounds dump more energy per voxel. A voxel breaks once it has absorbed durability.
// Tuned so a 9mm stops in ~35 cm of muscle and often stays inside the skull, while rifle rounds exit.
// Energy spent in a voxel also hurts its zone: energy / kJoulesPerHp * hpWeight, so organ hits count most.
struct LayerStats {
    float minLoss, drag, durability, hpWeight; // J, fraction, J, multiplier
};
const LayerStats kLayerStats[] = {
    {0.0f, 0.0f, 0.0f, 0.0f},        // Empty
    {20.0f, 0.03f, 30.0f, 0.5f},     // Skin
    {40.0f, 0.06f, 60.0f, 1.0f},     // Muscle
    {150.0f, 0.15f, 400.0f, 1.5f},   // Bone: hardest to get through and to break
    {25.0f, 0.04f, 40.0f, 3.0f},     // Organ
};
constexpr float kJoulesPerHp = 20.0f;
constexpr float kMaxHp[Zombie::ZoneCount] = {80, 100, 80, 55, 55, 70, 70}; // head, thorax, stomach, arms, legs
// Bleeding, in HP per second: each organ voxel hit, each voxel a fragment tears, each open wound, each limb shot or
// cut off (on the thorax), and per voxel blown out of a hole in the head or torso.
constexpr float kOrganBleed = 0.15f, kFragmentBleed = 0.1f, kWoundBleed = 0.4f, kStumpBleed = 3.0f;
constexpr float kHoleBleedPerVoxel = 0.03f;
constexpr float kMaxBleed = 8.0f; // per zone
constexpr float kFragmentThreshold = 60.0f; // J a round must dump into bone to shatter it
constexpr float kWalkSpeed = 0.5f, kLimpSpeed = 0.2f;   // m/s standing; limping on one blacked-out leg
constexpr float kCrawlSpeedPerArm = 0.12f;             // m/s per working arm when crawling
constexpr float kBlackedArmPull = 0.4f;                // a blacked-out arm still drags the body, weakly
constexpr float kStopDistance = 1.2f;                  // stops this far from its target
constexpr float kTurnRate = 1.5f;                      // rad/s
constexpr float kFallTime = 1.5f, kBlendTime = 0.5f;   // lie as a ragdoll, then blend into the crawl
constexpr float kGetUpTime = 1.0f;                     // or, legs still working, back onto its feet
constexpr float kFloorLimit = 4.5f;                    // keeps it on the floor slab
constexpr float kAmputationEnergy = 2500.0f; // J one round must dump into a limb to cut it through at the wound
constexpr float kSpillFraction = 0.5f;      // share of what a blacked-out part can't absorb that spreads over the body

Zombie::Zone zoneOf(int part, glm::ivec3 v) {
    switch (part) {
    case Zombie::Head: return Zombie::ZoneHead;
    case Zombie::Torso: return v.y >= 11 ? Zombie::ZoneThorax : Zombie::ZoneStomach;
    default: return Zombie::Zone(limbOf(part) + 1); // ArmL..LegR line up with ZoneArmL..ZoneLegR
    }
}
constexpr float kCavityScale = 0.8f; // wound radius in voxels per sqrt(deposited J / 40)
constexpr float kMaxCavity = 5.0f;
constexpr float kWoundChannel = 1.0f; // voxels torn open around a round's path whatever it deposits (bone excepted)
// Hit reactions scale with the momentum the round carries (9mm 2.8, 5.56 3.7, 7.62 5.9, .50 BMG 40 N s), exaggerated
// well past real physics so every hit reads. A standing or crawling zombie is shoved back, rocked by damped springs and
// staggers to a halt; a ragdoll or a loose part just gets the velocity. Rates are rad/s per N s, speeds m/s per N s.
constexpr float kFlinchPerNs = 2.0f, kMaxFlinchRate = 25.0f;
constexpr float kShovePerNs = 0.18f, kMaxShove = 4.0f, kShoveDecay = 5.0f;
constexpr float kStaggerPerNs = 0.12f, kMaxStagger = 1.5f; // seconds
constexpr float kKickSpeedPerNs = 0.25f, kMaxKickSpeed = 8.0f;
// A hit carrying this much (a .50 BMG, not any rifle) knocks it off its feet: the upper body is thrown back at
// kKnockdownSpeed over the planted legs, so it topples. It gets up again if its legs still work.
constexpr float kKnockdownNs = 20.0f, kKnockdownSpeed = 2.5f;
constexpr float kKickStiffness = 150.0f, kKickDamping = 15.0f; // a little under critical: one small rebound
constexpr float kTwistBoost = 2.0f; // the upper body turns about the spine more readily than it bends at the hips

// Rotation by a rotation vector (axis * angle).
glm::mat4 rotationOf(const glm::vec3& v) {
    const float a = glm::length(v);
    return a > 1e-6f ? glm::rotate(glm::mat4(1.0f), a, v / a) : glm::mat4(1.0f);
}
void addSpin(glm::vec3& rate, const glm::vec3& add) {
    rate += add;
    if (const float l = glm::length(rate); l > kMaxFlinchRate) rate *= kMaxFlinchRate / l; // rapid fire doesn't fold it in half
}

// Entry and exit of segment a->b (parameter 0..1) through the box [0, dims]; false if it misses.
bool clipToBox(glm::vec3 a, glm::vec3 b, glm::vec3 dims, float& t0, float& t1) {
    t0 = 0.0f;
    t1 = 1.0f;
    const glm::vec3 d = b - a;
    for (int i = 0; i < 3; ++i) {
        if (std::abs(d[i]) < 1e-9f) {
            if (a[i] < 0.0f || a[i] > dims[i]) return false;
            continue;
        }
        float n = (0.0f - a[i]) / d[i], f = (dims[i] - a[i]) / d[i];
        if (n > f) std::swap(n, f);
        t0 = std::max(t0, n);
        t1 = std::min(t1, f);
        if (t0 > t1) return false;
    }
    return true;
}
} // namespace

Zombie::Zombie(const std::string& skinPath) {
    resetCollisionGroups();
    std::vector<uint8_t> skin;
    if (skinPath.empty()) {
        skin = makeDefaultSkin();
    } else {
        int w, h, n;
        stbi_uc* data = stbi_load(skinPath.c_str(), &w, &h, &n, 4);
        if (!data) throw std::runtime_error("Cannot load skin " + skinPath + ": " + stbi_failure_reason());
        skin.assign(data, data + size_t(w) * size_t(h) * 4);
        stbi_image_free(data);
        if (w != kAtlasW || h != kAtlasH)
            throw std::runtime_error(skinPath + " must be " + std::to_string(kAtlasW) + "x" + std::to_string(kAtlasH) +
                                     " (see --export-skin)");
    }

    glGenTextures(1, &tex_);
    glBindTexture(GL_TEXTURE_2D, tex_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8_ALPHA8, kAtlasW, kAtlasH, 0, GL_RGBA, GL_UNSIGNED_BYTE, skin.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); // crisp pixel-art look
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    fillVoxels();
    for (int p = 0; p < PartCount; ++p) {
        makeVoxelVao(vaos_[p], vbos_[p]);
        rebuildMesh(p);
    }
}

void Zombie::fillVoxels() {
    for (int p = 0; p < PartCount; ++p) {
        const glm::ivec3 dims = voxelDims(p);
        voxels_[p].resize(size_t(dims.x) * dims.y * dims.z);
        damage_[p].assign(voxels_[p].size(), 0.0f);
        for (int z = 0; z < dims.z; ++z)
            for (int y = 0; y < dims.y; ++y)
                for (int x = 0; x < dims.x; ++x) voxels_[p][voxelIndex({x, y, z}, dims)] = layerAt(p, {x, y, z});
    }
}

Zombie::~Zombie() {
    for (const Debris& d : debris_) { // their physics bodies go with the physics world
        glDeleteBuffers(1, &d.vbo);
        glDeleteVertexArrays(1, &d.vao);
    }
    glDeleteTextures(1, &tex_);
    glDeleteBuffers(PartCount, vbos_.data());
    glDeleteVertexArrays(PartCount, vaos_.data());
}

// Emits every voxel face whose neighbour is empty. Faces on the part's outer surface sample the skin atlas
// (each skin pixel covers 2x2 voxels); faces exposed inside the part show their layer's material.
void Zombie::rebuildMesh(int p) {
    const std::vector<float> mesh = meshVoxels(p, voxels_[p]);
    glBindBuffer(GL_ARRAY_BUFFER, vbos_[p]);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(mesh.size() * sizeof(float)), mesh.data(), GL_DYNAMIC_DRAW);
    vertexCounts_[p] = GLsizei(mesh.size() / kVertexFloats);
}

std::vector<float> Zombie::meshVoxels(int p, const std::vector<uint8_t>& vox) const {
    const PartDef& def = kParts[p];
    const glm::ivec3 dims = voxelDims(p);
    auto inside = [&](glm::ivec3 v) { return glm::all(glm::greaterThanEqual(v, glm::ivec3(0))) && glm::all(glm::lessThan(v, dims)); };
    auto solid = [&](glm::ivec3 v) {
        return inside(v) && layerVisible_[vox[voxelIndex(v, dims)]];
    };

    std::vector<float> mesh;
    for (int z = 0; z < dims.z; ++z)
        for (int y = 0; y < dims.y; ++y)
            for (int x = 0; x < dims.x; ++x) {
                const glm::ivec3 v(x, y, z);
                if (!solid(v)) continue;
                const uint8_t layer = vox[voxelIndex(v, dims)];
                const glm::vec3 centre = (glm::vec3(v) + 0.5f - glm::vec3(dims) * 0.5f) * kVox;
                for (int f = 0; f < FaceCount; ++f) {
                    const FaceBasis& b = kBasis[f];
                    const glm::ivec3 next = v + glm::ivec3(b.n);
                    if (solid(next)) continue;
                    const bool skinSurface = layer == Skin && !inside(next);
                    const glm::vec4 look = skinSurface ? glm::vec4(0.0f) : kLayerLook[layer];

                    // Voxel position on the face as seen from outside: column from the left, row from the top.
                    const int col = b.r[b.rAxis] > 0 ? v[b.rAxis] : dims[b.rAxis] - 1 - v[b.rAxis];
                    const int row = b.u[b.uAxis] > 0 ? dims[b.uAxis] - 1 - v[b.uAxis] : v[b.uAxis];
                    const bool side = f != Top && f != Bottom;
                    const Face skinFace = f == Top && def.skinY > 0 ? Bottom : Face(f); // forearm's elbow end: skin, not sleeve
                    const float u0 = float(faceOffset(skinFace, def.skin)) + col * 0.5f;
                    const float v0 = float(def.atlasRow + (side ? def.skinY : 0)) + row * 0.5f;

                    const glm::vec3 c = centre + b.n * (kVox * 0.5f), r = b.r * (kVox * 0.5f), u = b.u * (kVox * 0.5f);
                    // Corners TL, BL, BR, TR, counter-clockwise from outside.
                    const glm::vec3 pos[4] = {c - r + u, c - r - u, c + r - u, c + r + u};
                    const glm::vec2 uv[4] = {{u0, v0}, {u0, v0 + 0.5f}, {u0 + 0.5f, v0 + 0.5f}, {u0 + 0.5f, v0}};
                    for (int i : {0, 1, 2, 0, 2, 3})
                        mesh.insert(mesh.end(), {pos[i].x, pos[i].y, pos[i].z, b.n.x, b.n.y, b.n.z, uv[i].x / kAtlasW,
                                                 uv[i].y / kAtlasH, look.r, look.g, look.b, look.a});
                }
            }
    return mesh;
}

void Zombie::resetCollisionGroups() {
    // Parts joined in the ragdoll (and the two legs, side by side at the hips) pass through each other, and debris
    // passes through the body it came from: it spawns inside that part's (uncarved) physics box.
    collisionGroups_ = new JPH::GroupFilterTable(PartCount + 1);
    for (int p : {Head, ArmL, ArmR, LegL, LegR, ForearmL, ForearmR}) collisionGroups_->DisableCollision(Torso, p);
    collisionGroups_->DisableCollision(LegL, LegR);
    collisionGroups_->DisableCollision(ShinL, ShinR);
    for (int p : {ForearmL, ForearmR, ShinL, ShinR}) collisionGroups_->DisableCollision(limbOf(p), p);
    for (int p = 0; p < PartCount; ++p) collisionGroups_->DisableCollision(uint32_t(p), kDebrisGroup);
}

void Zombie::splitIslands(Physics& physics, int p, HitTally& tally, const glm::vec3& push, bool& anchorLost) {
    anchorLost = false;
    const glm::ivec3 dims = voxelDims(p);
    std::vector<uint8_t>& vox = voxels_[p];
    const bool jointed = attached_[p] && p != Torso;
    auto inAnchor = [&](int y) { return p == Head ? y <= 3 : y >= dims.y - 2; }; // the neck end, or the shoulder/hip joint

    // Flood-fill the solid voxels into connected islands (6-neighbour), counting how much of each is at the joint.
    std::vector<int> label(vox.size(), -1);
    std::vector<std::vector<size_t>> islands;
    std::vector<int> anchored;
    std::vector<size_t> stack;
    for (size_t start = 0; start < vox.size(); ++start) {
        if (vox[start] == Empty || label[start] >= 0) continue;
        const int id = int(islands.size());
        islands.emplace_back();
        anchored.push_back(0);
        label[start] = id;
        stack.push_back(start);
        while (!stack.empty()) {
            const size_t i = stack.back();
            stack.pop_back();
            islands[id].push_back(i);
            const glm::ivec3 v(int(i % dims.x), int(i / dims.x % dims.y), int(i / (size_t(dims.x) * dims.y)));
            anchored[id] += inAnchor(v.y);
            for (const glm::ivec3& d : {glm::ivec3(1, 0, 0), glm::ivec3(-1, 0, 0), glm::ivec3(0, 1, 0), glm::ivec3(0, -1, 0),
                                        glm::ivec3(0, 0, 1), glm::ivec3(0, 0, -1)}) {
                const glm::ivec3 n = v + d;
                if (glm::any(glm::lessThan(n, glm::ivec3(0))) || glm::any(glm::greaterThanEqual(n, dims))) continue;
                const size_t ni = voxelIndex(n, dims);
                if (vox[ni] != Empty && label[ni] < 0) {
                    label[ni] = id;
                    stack.push_back(ni);
                }
            }
        }
    }
    if (islands.size() <= 1) { // still in one piece; it only comes away if nothing is left at the joint
        anchorLost = jointed && !islands.empty() && anchored[0] == 0;
        return;
    }

    size_t keep = 0, largest = 0;
    for (size_t k = 1; k < islands.size(); ++k) {
        if (islands[k].size() > islands[largest].size()) largest = k;
        if (anchored[k] > anchored[keep] || (anchored[k] == anchored[keep] && islands[k].size() > islands[keep].size())) keep = k;
    }
    // The joint end is gone, or only a sliver (2 rows or less) is left there: the rest of the part comes away whole.
    auto rowSpan = [&](size_t k) {
        int lo = INT_MAX, hi = INT_MIN;
        for (size_t i : islands[k]) {
            const int y = int(i / dims.x % dims.y);
            lo = std::min(lo, y);
            hi = std::max(hi, y);
        }
        return hi - lo + 1;
    };
    if (!jointed) keep = largest;
    else if (anchored[keep] == 0 || (keep != largest && rowSpan(keep) <= 2)) {
        anchorLost = true;
        keep = largest;
    }

    const glm::mat4 gridToWorld = physics.transform(bodies_[p]) * glm::scale(glm::mat4(1.0f), glm::vec3(kVox)) *
                                  glm::translate(glm::mat4(1.0f), -glm::vec3(dims) * 0.5f);
    for (size_t k = 0; k < islands.size(); ++k) {
        if (k == keep) continue;
        if (islands[k].size() >= kMinDebrisVoxels) {
            spawnDebris(physics, p, islands[k], push);
            ++tally.debris;
            continue;
        }
        for (size_t i : islands[k]) { // too small to bother simulating: spray it as particles
            const glm::vec3 cell(float(i % dims.x), float(i / dims.x % dims.y), float(i / (size_t(dims.x) * dims.y)));
            tally.broken.push_back({glm::vec3(gridToWorld * glm::vec4(cell + 0.5f, 1.0f)), Layer(vox[i])});
            vox[i] = Empty;
        }
    }
}

void Zombie::spawnDebris(Physics& physics, int p, const std::vector<size_t>& cells, const glm::vec3& push) {
    if (debris_.size() >= kMaxDebris) removeDebris(physics, 0);
    const glm::ivec3 dims = voxelDims(p);
    Debris d;
    d.part = p;
    d.voxels.assign(voxels_[p].size(), Empty);
    glm::ivec3 lo(INT_MAX), hi(INT_MIN);
    for (size_t i : cells) {
        const glm::ivec3 v(int(i % dims.x), int(i / dims.x % dims.y), int(i / (size_t(dims.x) * dims.y)));
        lo = glm::min(lo, v);
        hi = glm::max(hi, v);
        d.voxels[i] = voxels_[p][i];
        voxels_[p][i] = Empty;
    }
    const glm::vec3 size = glm::vec3(hi - lo + 1);
    d.offset = (glm::vec3(lo) + size * 0.5f - glm::vec3(dims) * 0.5f) * kVox;
    const glm::mat4 world = physics.transform(bodies_[p]) * glm::translate(glm::mat4(1.0f), d.offset);
    d.body = physics.addBox(glm::max(size * kVox * 0.5f - 0.005f, glm::vec3(0.01f)), glm::vec3(world[3]),
                            glm::quat_cast(glm::mat3(world)), JPH::EMotionType::Dynamic);
    physics.setCollisionGroup(d.body, collisionGroups_, 0, kDebrisGroup);
    std::uniform_real_distribution<float> jitter(-1.0f, 1.0f);
    physics.addVelocity(d.body, push * 0.6f + glm::vec3(jitter(rng_), 1.0f + 0.5f * jitter(rng_), jitter(rng_)));

    makeVoxelVao(d.vao, d.vbo);
    const std::vector<float> mesh = meshVoxels(p, d.voxels);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(mesh.size() * sizeof(float)), mesh.data(), GL_DYNAMIC_DRAW);
    d.vertexCount = GLsizei(mesh.size() / kVertexFloats);
    debris_.push_back(std::move(d));
}

void Zombie::removeDebris(Physics& physics, size_t index) {
    const Debris& d = debris_[index];
    physics.remove(d.body);
    glDeleteBuffers(1, &d.vbo);
    glDeleteVertexArrays(1, &d.vao);
    debris_.erase(debris_.begin() + std::ptrdiff_t(index));
}

void Zombie::setLayerVisible(Layer layer, bool visible) {
    if (layer == Empty || layerVisible_[layer] == visible) return;
    layerVisible_[layer] = visible;
    for (int p = 0; p < PartCount; ++p) rebuildMesh(p);
    for (Debris& d : debris_) {
        const std::vector<float> mesh = meshVoxels(d.part, d.voxels);
        glBindBuffer(GL_ARRAY_BUFFER, d.vbo);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(mesh.size() * sizeof(float)), mesh.data(), GL_DYNAMIC_DRAW);
        d.vertexCount = GLsizei(mesh.size() / kVertexFloats);
    }
}

bool Zombie::exportDefaultSkin(const std::string& path) {
    const std::vector<uint8_t> skin = makeDefaultSkin();
    return stbi_write_png(path.c_str(), kAtlasW, kAtlasH, 4, skin.data(), kAtlasW * 4) != 0;
}

glm::mat4 Zombie::rootTransform() const {
    const glm::mat4 standing = glm::rotate(glm::translate(glm::mat4(1), {rootPos_.x, -0.5f, rootPos_.y}), rootYaw_, {0, 1, 0});
    if (!crawling_) return standing;
    // Prone: tipped forward onto its chest, head pointing the way it faces, torso resting on the floor.
    const float halfDepth = kParts[Torso].size.z * kPx * 0.5f;
    return glm::translate(standing, {0, halfDepth + 0.01f, 0}) * glm::rotate(glm::mat4(1), glm::half_pi<float>(), {1, 0, 0}) *
           glm::translate(glm::mat4(1), -kParts[Torso].center * kPx);
}

glm::quat Zombie::partRotation(int part, float t) const {
    const glm::vec3 X(1, 0, 0), Z(0, 0, 1);
    const int limb = limbOf(part);
    const bool arm = limb == ArmL || limb == ArmR, leg = limb == LegL || limb == LegR;
    const bool forearm = arm && isLower(part), shin = leg && isLower(part);
    const bool blacked = (arm || leg) && health_[limb + 1].hp <= 0.0f;
    const float side = limb == ArmL || limb == LegL ? 1.0f : -1.0f; // left and right move in opposite phase
    const float stride = moving_ ? std::sin(walkPhase_) * side : 0.0f;

    // Elbows only flex (negative about X, the hand coming forward), and stay inside the ragdoll joint's range.
    if (forearm) {
        if (crawling_) return glm::angleAxis(glm::radians(blacked ? -3.0f : -10.0f - 10.0f * stride), X); // lifts the hand to reach
        if (blacked) return glm::angleAxis(glm::radians(-4.0f) + 0.04f * std::sin(1.7f * t + 0.6f), X); // dangles
        // The raised right arm reaches out nearly straight; the hanging left one keeps a slack bend.
        const float bend = part == ForearmR ? 15.0f + 5.0f * std::sin(1.3f * t + 0.5f) : 35.0f + 10.0f * std::sin(1.1f * t + 1.5f);
        return glm::angleAxis(glm::radians(-bend - 6.0f * stride), X);
    }
    // Knees only flex (positive about X, the foot going back): most while the leg swings forward, else nearly straight.
    if (shin) {
        if (crawling_) return glm::angleAxis(glm::radians(8.0f), X); // drags
        if (blacked) return glm::angleAxis(glm::radians(2.0f), X);  // locked stiff
        const float swingForward = moving_ ? std::max(0.0f, -std::cos(walkPhase_) * side) : 0.0f;
        return glm::angleAxis(glm::radians(5.0f + 35.0f * swingForward), X);
    }
    if (crawling_) { // body frame is lying face down: -180 degrees points an arm past the head, along the floor
        if (part == Head) return glm::angleAxis(glm::radians(-50.0f), X); // lift the face to look ahead
        if (arm) return glm::angleAxis(glm::radians(-180.0f + (blacked ? 7.0f : 18.0f) * stride), X); // weaker paddle when blacked out
        return glm::angleAxis(glm::radians(4.0f * stride), X); // legs drag behind
    }
    switch (part) {
    case Head:
        return glm::angleAxis(glm::radians(12.0f) + 0.05f * std::sin(0.9f * t), Z) *
               glm::angleAxis(glm::radians(8.0f + 4.0f * std::sin(0.7f * t)), X);
    case ArmR:
        if (blacked) return glm::angleAxis(0.05f * std::sin(1.7f * t), X); // hangs limp
        return glm::angleAxis(glm::radians(-80.0f + 6.0f * std::sin(1.3f * t) + 8.0f * stride), X);
    case ArmL:
        if (blacked) return glm::angleAxis(0.05f * std::sin(1.7f * t), X);
        return glm::angleAxis(glm::radians(-30.0f + 12.0f * std::sin(1.1f * t + 1.0f) + 8.0f * stride), X) *
               glm::angleAxis(glm::radians(-8.0f), Z);
    case LegL:
    case LegR: return glm::angleAxis(glm::radians((blacked ? 5.0f : 25.0f) * stride), X); // a blacked-out leg drags stiffly
    default: return glm::quat(1, 0, 0, 0);
    }
}

glm::mat4 Zombie::poseWorld(Part part, float time) const {
    const PartDef& def = kParts[part];
    // A forearm or shin moves in its upper arm's or thigh's frame (character space, as the upper arm has carried it).
    glm::mat4 parent = isLower(part) ? poseWorld(Part(limbOf(part)), time) *
                                             glm::translate(glm::mat4(1), -kParts[limbOf(part)].center * kPx)
                                       : rootTransform();
    if (part == Head || part == Torso || part == ArmL || part == ArmR) { // hits rock the upper body about the hips
        const glm::vec3 hip = kParts[Torso].pivot * kPx;
        parent = parent * glm::translate(glm::mat4(1), hip) * rotationOf(lean_.angle) * glm::translate(glm::mat4(1), -hip);
    }
    return parent * glm::translate(glm::mat4(1), def.pivot * kPx) * rotationOf(flinch_[part].angle) *
           glm::mat4_cast(partRotation(part, time)) *
           glm::translate(glm::mat4(1), (def.center - def.pivot) * kPx);
}

bool Zombie::endGone(int p) const {
    const glm::ivec3 dims = voxelDims(p);
    for (int z = 0; z < dims.z; ++z)
        for (int y = 0; y < 3; ++y)
            for (int x = 0; x < dims.x; ++x)
                if (voxels_[p][voxelIndex({x, y, z}, dims)] != Empty) return false;
    return true;
}

bool Zombie::legsGone() const {
    // A leg is no use without its foot end (shot off as debris leaves a stump), or once it has come off entirely.
    return !attached_[ShinL] || !attached_[ShinR] || endGone(ShinL) || endGone(ShinR) || // a lost thigh takes its shin
           (health_[ZoneLegL].hp <= 0.0f && health_[ZoneLegR].hp <= 0.0f);
}

void Zombie::stopRagdoll(Physics& physics) {
    for (int p = 0; p < PartCount; ++p) {
        if (!attached_[p]) continue; // a lost arm keeps its elbow
        if (joints_[p]) physics.removeJoint(joints_[p]);
        joints_[p] = nullptr;
        blendFrom_[p] = physics.transform(bodies_[p]);
        physics.makeKinematic(bodies_[p]);
    }
    const glm::vec3 torso = glm::vec3(blendFrom_[Torso][3]);
    rootPos_ = {torso.x, torso.z};
    ragdoll_ = false;
    crawling_ = legsGone(); // knocked down with its legs still working: it gets back up
    blend_ = 0.0f;
    blendTime_ = crawling_ ? kBlendTime : kGetUpTime;
}

void Zombie::reset(Physics& physics, float time) {
    while (!debris_.empty()) removeDebris(physics, debris_.size() - 1);
    resetCollisionGroups();
    for (JPH::Constraint*& joint : joints_) { // joints go before the bodies they hold
        if (joint) physics.removeJoint(joint);
        joint = nullptr;
    }
    if (hasBodies_)
        for (JPH::BodyID id : bodies_) physics.remove(id);
    for (int z = 0; z < ZoneCount; ++z) health_[z] = {kMaxHp[z], kMaxHp[z]}; // first: the pose depends on it
    clearKick(); // so does any hit reaction still playing
    rng_.seed(1234); // the same scenario plays out the same, whatever happened before the reset
    rootPos_ = glm::vec2(0.0f);
    rootYaw_ = -0.35f;
    walkPhase_ = fallTimer_ = 0.0f;
    blend_ = 1.0f;
    moving_ = crawling_ = false;
    for (int p = 0; p < PartCount; ++p) {
        const glm::mat4 m = poseWorld(Part(p), time);
        // 1 cm smaller than the mesh so parts never start out touching; touching boxes wedge a detached leg
        // between the torso and the floor.
        bodies_[p] = physics.addBox(glm::vec3(kParts[p].size) * kPx * 0.5f - 0.01f, glm::vec3(m[3]), glm::quat_cast(glm::mat3(m)),
                                    JPH::EMotionType::Kinematic);
        physics.setCollisionGroup(bodies_[p], collisionGroups_, 0, uint32_t(p));
        attached_[p] = true;
    }
    hasBodies_ = true;
    dead_ = bledOut_ = ragdoll_ = false;
    fillVoxels();
    for (int p = 0; p < PartCount; ++p) rebuildMesh(p);
}

void Zombie::drive(Physics& physics, float time, float dt, const glm::vec3& target, bool walk) {
    if (!hasBodies_ || dead_) return;
    if (!ragdoll_ && !crawling_ && legsGone()) ragdoll(physics, glm::vec3(0.0f)); // e.g. second leg bled to zero
    if (ragdoll_) {
        if ((fallTimer_ += dt) < kFallTime) return; // physics owns the body while it falls
        stopRagdoll(physics);
    }

    // Hit reactions settle back; a shove slides it back along the floor.
    lean_.step(dt);
    for (Spring& s : flinch_) s.step(dt);
    rootPos_ = glm::clamp(rootPos_ + shove_ * dt, glm::vec2(-kFloorLimit), glm::vec2(kFloorLimit));
    shove_ *= std::exp(-kShoveDecay * dt);
    stagger_ = std::max(0.0f, stagger_ - dt);

    // Turn towards the target and move: walk, limp, or pull itself along with whatever arms still work.
    const glm::vec2 to = glm::vec2(target.x, target.z) - rootPos_;
    float turn = std::atan2(to.x, to.y) - rootYaw_;
    turn = std::remainder(turn, glm::two_pi<float>());
    if (walk) rootYaw_ += std::clamp(turn, -kTurnRate * dt, kTurnRate * dt);
    float speed;
    if (crawling_) {
        // Every arm still attached pulls; a blacked-out one only weakly. Legs play no part in a crawl.
        float pull = 0.0f;
        for (int p : {ArmL, ArmR})
            if (attached_[p]) pull += health_[p + 1].hp > 0.0f ? 1.0f : kBlackedArmPull;
        speed = kCrawlSpeedPerArm * pull;
    } else {
        speed = health_[ZoneLegL].hp <= 0.0f || health_[ZoneLegR].hp <= 0.0f ? kLimpSpeed : kWalkSpeed;
    }
    moving_ = walk && speed > 0.0f && glm::length(to) > kStopDistance;
    // Reeling from a hit: it halts mid-stride (the pose holds) and eases back in over the last quarter second.
    speed *= glm::clamp(1.0f - stagger_ / 0.25f, 0.0f, 1.0f);
    if (moving_) {
        rootPos_ += glm::vec2(std::sin(rootYaw_), std::cos(rootYaw_)) * speed * dt;
        rootPos_ = glm::clamp(rootPos_, glm::vec2(-kFloorLimit), glm::vec2(kFloorLimit));
        walkPhase_ += speed * dt * (crawling_ ? 20.0f : 12.0f); // one stride cycle per ~0.5 m walked
    }

    blend_ = std::min(1.0f, blend_ + dt / blendTime_);
    const float k = glm::smoothstep(0.0f, 1.0f, blend_);
    for (int p = 0; p < PartCount; ++p) {
        if (!attached_[p]) continue;
        const glm::mat4 m = poseWorld(Part(p), time);
        glm::vec3 pos(m[3]);
        glm::quat rot = glm::quat_cast(glm::mat3(m));
        if (k < 1.0f) { // ease out of the pose it fell into
            pos = glm::mix(glm::vec3(blendFrom_[p][3]), pos, k);
            rot = glm::slerp(glm::quat_cast(glm::mat3(blendFrom_[p])), rot, k);
        }
        physics.moveKinematic(bodies_[p], pos, rot, dt);
    }
}

bool Zombie::hitVoxel(int p, glm::ivec3 v, float& energy, HitTally& tally, bool fragment) {
    const glm::ivec3 dims = voxelDims(p);
    std::vector<uint8_t>& vox = voxels_[p];
    std::vector<float>& dmg = damage_[p];
    auto breakVoxel = [&](size_t i, glm::ivec3 cell) {
        if (!fragment) tally.broken.push_back({glm::vec3(tally.toWorld * glm::vec4(glm::vec3(cell) + 0.5f, 1.0f)), Layer(vox[i])});
        vox[i] = Empty;
        ++tally.destroyed;
        ++tally.holeVoxels[zoneOf(p, cell)];
    };

    const size_t i = voxelIndex(v, dims);
    const uint8_t layer = vox[i];
    const LayerStats& st = kLayerStats[layer];
    const float loss = std::max(st.minLoss, energy * st.drag);
    const bool passes = energy > loss;
    const float deposit = passes ? loss : energy;
    energy -= deposit;
    if (passes) {
        breakVoxel(i, v);
    } else if ((dmg[i] += deposit) >= st.durability) {
        breakVoxel(i, v); // the round stopped here, but what it left behind still broke the voxel
    }

    tally.energy[p] += deposit;
    if (!fragment) {
        tally.hitRowSum[p] += float(v.y);
        tally.hitPosSum[p] += glm::vec3(tally.toWorld * glm::vec4(glm::vec3(v) + 0.5f, 1.0f));
        ++tally.hitCount[p];
    }
    const Zone zone = zoneOf(p, v);
    tally.damage[zone] += deposit / kJoulesPerHp * st.hpWeight;
    if (layer == Organ) tally.bleed[zone] += kOrganBleed;
    if (fragment && (layer == Muscle || layer == Organ)) tally.bleed[zone] += kFragmentBleed;
    if (layer == Skin && vox[i] == Empty) tally.skinBroken[zone] = true;
    if (!fragment && layer == Bone && deposit >= kFragmentThreshold) throwFragments(p, v, deposit, tally);

    // Wound cavity: the deposited energy damages nearby voxels, falling off with distance. Close to the path the
    // round itself tears soft tissue open; bone still has to be broken by energy.
    const float cavity = std::min(kMaxCavity, kCavityScale * std::sqrt(deposit / 40.0f));
    const float radius = fragment ? cavity : std::max(cavity, kWoundChannel);
    const int r = int(radius);
    for (int z = v.z - r; z <= v.z + r; ++z)
        for (int y = v.y - r; y <= v.y + r; ++y)
            for (int x = v.x - r; x <= v.x + r; ++x) {
                const glm::ivec3 n(x, y, z);
                if (n == v || glm::any(glm::lessThan(n, glm::ivec3(0))) || glm::any(glm::greaterThanEqual(n, dims))) continue;
                const float dist = glm::length(glm::vec3(n - v));
                const size_t ni = voxelIndex(n, dims);
                if (dist > radius || vox[ni] == Empty) continue;
                // Only beside and behind the round: clearing what is ahead would let it through for free.
                if (!fragment && dist <= kWoundChannel && vox[ni] != Bone && glm::dot(glm::vec3(n - v), tally.dir) <= 0.0f)
                    breakVoxel(ni, n);
                else if ((dmg[ni] += deposit * (1.0f - dist / (radius + 1.0f))) >= kLayerStats[vox[ni]].durability) breakVoxel(ni, n);
            }
    return passes;
}

// Shattered bone and bullet pieces fly on in a cone around the round's direction, tearing through what is
// behind the bone (the cause of internal bleeding even when the round itself stops).
void Zombie::throwFragments(int p, glm::ivec3 from, float deposit, HitTally& tally) {
    const glm::ivec3 dims = voxelDims(p);
    std::uniform_real_distribution<float> jitter(-0.6f, 0.6f);
    const int count = deposit > 300.0f ? 3 : 2;
    for (int k = 0; k < count; ++k) {
        const glm::vec3 dir = glm::normalize(tally.dir + glm::vec3(jitter(rng_), jitter(rng_), jitter(rng_)));
        float energy = 20.0f + 0.25f * deposit / float(count);
        glm::vec3 pos = glm::vec3(from) + 0.5f;
        glm::ivec3 last = from;
        while (energy > 0.0f) {
            pos += dir * 0.5f; // half-voxel steps never skip a voxel
            const glm::ivec3 cell(glm::floor(pos));
            if (glm::any(glm::lessThan(cell, glm::ivec3(0))) || glm::any(glm::greaterThanEqual(cell, dims))) break;
            if (cell == last) continue;
            last = cell;
            if (voxels_[p][voxelIndex(cell, dims)] != Empty) hitVoxel(p, cell, energy, tally, true);
        }
        ++tally.fragments;
    }
}

bool Zombie::boneSevered(int p) const {
    if (p == Head || p == Torso) return false;
    const glm::ivec3 dims = voxelDims(p);
    for (int y = 1; y < dims.y - 1; ++y) {
        bool hadBone = false, hasBone = false, hasAny = false; // hanging on by flesh: no bone left in a row that remains
        for (int z = 0; z < dims.z; ++z)
            for (int x = 0; x < dims.x; ++x) {
                const uint8_t now = voxels_[p][voxelIndex({x, y, z}, dims)];
                hasAny |= now != Empty;
                if (layerAt(p, {x, y, z}) == Bone) {
                    hadBone = true;
                    hasBone |= now == Bone;
                }
            }
        if (hadBone && hasAny && !hasBone) return true;
    }
    return false;
}

void Zombie::detach(Physics& physics, int p, const glm::vec3& push) {
    if (!attached_[p]) return;
    attached_[p] = false;
    if (joints_[p]) {
        physics.removeJoint(joints_[p]);
        joints_[p] = nullptr;
    }
    collisionGroups_->EnableCollision(Torso, uint32_t(p)); // a loose limb collides with the body again
    if (p == LegL || p == LegR) collisionGroups_->EnableCollision(LegL, LegR);
    if (p == ShinL || p == ShinR) collisionGroups_->EnableCollision(ShinL, ShinR);
    if (isLower(p)) collisionGroups_->EnableCollision(uint32_t(limbOf(p)), uint32_t(p));
    std::uniform_real_distribution<float> spin(-6.0f, 6.0f);
    physics.makeDynamic(bodies_[p], push + glm::vec3(0, 1.5f, 0), {spin(rng_), spin(rng_), spin(rng_)});
    if (p >= ArmL && p <= LegR) { // the forearm or shin goes with it, still hinged at the elbow or knee
        const int f = lowerOf(p);
        if (attached_[f]) {
            attached_[f] = false;
            collisionGroups_->EnableCollision(Torso, uint32_t(f));
            if (f == ShinL || f == ShinR) collisionGroups_->EnableCollision(ShinL, ShinR);
            physics.makeDynamic(bodies_[f], push + glm::vec3(0, 1.5f, 0), glm::vec3(0.0f));
            if (!joints_[f]) joint(physics, f);
        }
    }
    if (p != Head && p != Torso) {
        Health& limb = health_[limbOf(p) + 1];
        limb.hp = 0.0f;
        limb.bleedInternal = limb.bleedExternal = 0.0f; // it bleeds from the stump now
        health_[ZoneThorax].bleedExternal = std::min(kMaxBleed, health_[ZoneThorax].bleedExternal + kStumpBleed);
    }
}

void Zombie::takeDamage(Physics& physics, Zone zone, float hp, bool bleeding) {
    if (dead_ || hp <= 0.0f) return;
    Health& h = health_[zone];
    const float taken = std::min(h.hp, hp);
    h.hp -= taken;
    if (zone == ZoneHead || zone == ZoneThorax) {
        if (h.hp <= 0.0f) {
            bledOut_ = bleeding;
            die(physics);
        }
        return;
    }
    const float rest = (hp - taken) * kSpillFraction;
    if (rest <= 0.0f) return;
    std::vector<Zone> targets;
    for (int z = 0; z < ZoneCount; ++z)
        if (z != zone && health_[z].hp > 0.0f && !lost(z)) targets.push_back(Zone(z));
    if (targets.empty()) {
        bledOut_ = bleeding; // nothing left to take the damage
        die(physics);
        return;
    }
    for (Zone t : targets) takeDamage(physics, t, rest / float(targets.size()), bleeding);
}

void Zombie::die(Physics& physics) {
    dead_ = true;
    ragdoll(physics, glm::vec3(0.0f));
}

void Zombie::ragdoll(Physics& physics, const glm::vec3& push) {
    if (ragdoll_) return;
    ragdoll_ = true;
    crawling_ = false;
    fallTimer_ = 0.0f;
    clearKick(); // physics carries it from here; the crawl pose starts clean
    for (int p = 0; p < PartCount; ++p)
        if (attached_[p]) physics.makeDynamic(bodies_[p], push, glm::vec3(0.0f));
    for (int p = 0; p < PartCount; ++p)
        if (p != Torso && attached_[p]) joint(physics, p);
}

void Zombie::joint(Physics& physics, int p) {
    // Joint limits, relative to the rest pose (limbs hanging straight down, head upright), in degrees:
    // forward/back swing about the middle of the range (bend), sideways swing, twist either way.
    struct Limits {
        float forwardBack, sideways, twist, bend;
    };
    const Limits lim = p == Head                ? Limits{35, 25, 50, 0}
                       : p == ForearmL || p == ForearmR ? Limits{75, 10, 30, 70} // elbow: -5 to 145 degrees of flex, little else
                       : p == ShinL || p == ShinR       ? Limits{75, 8, 15, -70} // knee: the same, bending backwards
                       : p == ArmL || p == ArmR ? Limits{100, 70, 60, 0}
                                                : Limits{70, 30, 20, 0};
    const int parent = isLower(p) ? limbOf(p) : int(Torso);
    const PartDef &a = kParts[parent], &part = kParts[p];
    SwingTwistJoint j;
    j.pivotA = (part.pivot - a.center) * kPx;
    j.pivotB = (part.pivot - part.center) * kPx;
    j.twistAxis = p == Head ? glm::vec3(0, 1, 0) : glm::vec3(0, -1, 0); // from the joint along the part
    j.planeAxis = glm::vec3(0, 0, 1);                                      // forward
    j.planeCone = glm::radians(lim.forwardBack);
    j.normalCone = glm::radians(lim.sideways);
    j.twistMin = -glm::radians(lim.twist);
    j.twistMax = glm::radians(lim.twist);
    j.restBend = glm::radians(lim.bend);
    joints_[p] = physics.addJoint(bodies_[parent], bodies_[p], j);
}

void Zombie::bleed(Physics& physics, float dt) {
    if (dead_ || !hasBodies_) return;
    for (int z = 0; z < ZoneCount; ++z) {
        const Health& h = health_[z];
        if (const float rate = h.bleedInternal + h.bleedExternal; rate > 0.0f) takeDamage(physics, Zone(z), rate * dt, true);
    }
}

const char* Zombie::zoneName(Zone zone) {
    static const char* names[] = {"Head", "Thorax", "Stomach", "Left arm", "Right arm", "Left leg", "Right leg"};
    return names[zone];
}

Zombie::Impact Zombie::impact(Physics& physics, const glm::vec3& a, const glm::vec3& b, float& energy, float mass) {
    Impact out;
    if (!hasBodies_ || energy <= 0.0f) return out;
    // shortcut: a round whose path through the body is split over two calls kicks twice; segments are metres long.
    const float momentum = std::sqrt(2.0f * mass * energy); // carried in, N s

    // The segment in each part's voxel space (one unit per voxel, origin at the grid corner), in order of entry.
    struct Crossing {
        int part;
        float t0, t1;
        glm::vec3 a, b;
    };
    std::vector<Crossing> crossings;
    for (int p = 0; p < PartCount; ++p) {
        const glm::mat4 toLocal = glm::inverse(physics.transform(bodies_[p]));
        const glm::vec3 half = glm::vec3(voxelDims(p)) * 0.5f;
        const glm::vec3 la = glm::vec3(toLocal * glm::vec4(a, 1.0f)) / kVox + half;
        const glm::vec3 lb = glm::vec3(toLocal * glm::vec4(b, 1.0f)) / kVox + half;
        float t0, t1;
        if (clipToBox(la, lb, half * 2.0f, t0, t1)) crossings.push_back({p, t0, t1, la, lb});
    }
    std::sort(crossings.begin(), crossings.end(), [](const Crossing& x, const Crossing& y) { return x.t0 < y.t0; });

    HitTally tally;
    std::array<bool, PartCount> dirty{};
    for (const Crossing& c : crossings) {
        // Amanatides-Woo voxel walk from entry to exit.
        const glm::ivec3 dims = voxelDims(c.part);
        const glm::vec3 d = c.b - c.a;
        tally.dir = glm::normalize(d);
        tally.toWorld = physics.transform(bodies_[c.part]) * glm::scale(glm::mat4(1.0f), glm::vec3(kVox)) *
                        glm::translate(glm::mat4(1.0f), -glm::vec3(dims) * 0.5f);
        const glm::vec3 start = c.a + d * c.t0;
        glm::ivec3 v = glm::clamp(glm::ivec3(glm::floor(start)), glm::ivec3(0), dims - 1);
        glm::ivec3 step;
        glm::vec3 tMax, tDelta;
        for (int i = 0; i < 3; ++i) {
            step[i] = d[i] > 0 ? 1 : -1;
            tDelta[i] = std::abs(d[i]) > 1e-9f ? 1.0f / std::abs(d[i]) : 1e30f;
            const float boundary = float(v[i] + (d[i] > 0 ? 1 : 0));
            tMax[i] = std::abs(d[i]) > 1e-9f ? c.t0 + (boundary - start[i]) / d[i] : 1e30f;
        }
        float t = c.t0;
        while (t <= c.t1 && glm::all(glm::greaterThanEqual(v, glm::ivec3(0))) && glm::all(glm::lessThan(v, dims))) {
            if (voxels_[c.part][voxelIndex(v, dims)] != Empty) {
                out.hit = true;
                dirty[c.part] = true;
                if (!hitVoxel(c.part, v, energy, tally, false)) {
                    out.t = t;
                    break;
                }
            }
            const int axis = tMax.x < tMax.y ? (tMax.x < tMax.z ? 0 : 2) : (tMax.y < tMax.z ? 1 : 2);
            t = tMax[axis];
            tMax[axis] += tDelta[axis];
            v[axis] += step[axis];
        }
        if (energy <= 0.0f) break;
    }
    const glm::vec3 push = glm::normalize(b - a) * 3.0f;
    // Traumatic amputation: a round that dumps enough energy into a limb cuts it through where it passed. The rows
    // around the wound go entirely; the piece below then breaks off as debris and the stump stays on.
    std::array<bool, PartCount> cutThrough{};
    for (int p = ArmL; p < PartCount; ++p) {
        if (!attached_[p] || tally.energy[p] < kAmputationEnergy || tally.hitCount[p] == 0) continue;
        cutThrough[p] = true;
        const glm::ivec3 dims = voxelDims(p);
        const glm::mat4 gridToWorld = physics.transform(bodies_[p]) * glm::scale(glm::mat4(1.0f), glm::vec3(kVox)) *
                                      glm::translate(glm::mat4(1.0f), -glm::vec3(dims) * 0.5f);
        const int row = int(std::round(tally.hitRowSum[p] / float(tally.hitCount[p])));
        for (int y = std::max(0, row - 1); y <= std::min(dims.y - 1, row + 1); ++y)
            for (int z = 0; z < dims.z; ++z)
                for (int x = 0; x < dims.x; ++x) {
                    uint8_t& cell = voxels_[p][voxelIndex({x, y, z}, dims)];
                    if (cell == Empty) continue;
                    tally.broken.push_back({glm::vec3(gridToWorld * glm::vec4(glm::vec3(x, y, z) + 0.5f, 1.0f)), Layer(cell)});
                    cell = Empty;
                    ++tally.destroyed;
                }
        dirty[p] = true;
    }
    std::array<bool, PartCount> anchorLost{};
    for (int p = 0; p < PartCount; ++p)
        if (dirty[p]) {
            splitIslands(physics, p, tally, push, anchorLost[p]);
            rebuildMesh(p);
        }
    out.voxelsDestroyed = tally.destroyed;
    out.debris = tally.debris;
    out.fragments = tally.fragments;
    out.broken = std::move(tally.broken);
    if (!out.hit) return out;
    if (dead_) { // already a ragdoll
        kick(physics, b - a, momentum, tally);
        return out;
    }

    // Apply what the round did: bleeding first, then damage, then limbs whose bone has been shot through or that
    // took enough energy to be torn off.
    // A limb that has already come off is just meat: it still carves and sprays, but no longer hurts the zombie.
    for (int z = 0; z < ZoneCount; ++z) {
        if (lost(z)) continue;
        Health& h = health_[z];
        h.bleedInternal = std::min(kMaxBleed, h.bleedInternal + tally.bleed[z]);
        if (!tally.skinBroken[z]) continue;
        // Holes in the head and torso bleed by how much was blown out; limb wounds bleed a flat amount.
        const bool body = z == ZoneHead || z == ZoneThorax || z == ZoneStomach;
        const float wound = kWoundBleed + (body ? kHoleBleedPerVoxel * float(tally.holeVoxels[z]) : 0.0f);
        h.bleedExternal = std::min(kMaxBleed, h.bleedExternal + wound);
    }
    for (int z = 0; z < ZoneCount; ++z)
        if (tally.damage[z] > 0.0f && !lost(z)) takeDamage(physics, Zone(z), tally.damage[z], false);
    if (anchorLost[Head] && !dead_) { // neck shot through: off it comes
        detach(physics, Head, push);
        die(physics);
    }
    for (int p = ArmL; p < PartCount && !dead_; ++p)
        // A limb just cut through keeps its stump (its bone near the cut is gone, but that is the cut itself).
        if (attached_[p] && dirty[p] && (anchorLost[p] || (!cutThrough[p] && boneSevered(p)))) {
            detach(physics, p, push);
            if (isLegPart(p)) ragdoll(physics, push * 0.2f); // nothing to stand on: the body falls
        } else if (cutThrough[p] && attached_[p]) { // cut through but the stump stayed on: it bleeds like a lost limb
            health_[ZoneThorax].bleedExternal = std::min(kMaxBleed, health_[ZoneThorax].bleedExternal + kStumpBleed);
        }
    for (int f : {ForearmL, ForearmR, ShinL, ShinR}) // nothing left to hinge on
        if (!dead_ && attached_[f] && dirty[limbOf(f)] && endGone(limbOf(f))) {
            detach(physics, f, push);
            if (isLegPart(f)) ragdoll(physics, push * 0.2f);
        }
    kick(physics, b - a, momentum, tally); // last, so a body this round knocked down still gets it
    return out;
}

void Zombie::Spring::step(float dt) {
    rate += (-kKickStiffness * angle - kKickDamping * rate) * dt;
    angle += rate * dt;
}

void Zombie::clearKick() {
    lean_ = {};
    flinch_ = {};
    shove_ = glm::vec2(0.0f);
    stagger_ = 0.0f;
}

void Zombie::kick(Physics& physics, const glm::vec3& path, float momentum, const HitTally& tally) {
    float total = 0.0f;
    for (float e : tally.energy) total += e;
    if (total <= 0.0f) return;
    const glm::vec3 dir = glm::normalize(path);
    const glm::mat3 toLocal = glm::transpose(glm::mat3(rootTransform())); // world to character space (rigid transform)
    const glm::vec3 local = toLocal * dir;
    auto jointOf = [&](int p) { // where a part's joint is now, in the world
        return glm::vec3(physics.transform(bodies_[p]) * glm::vec4((kParts[p].pivot - kParts[p].center) * kPx, 1.0f));
    };
    const glm::vec3 hip = jointOf(Torso);
    float posed = 0.0f; // momentum taken by parts that follow the animation
    for (int p = 0; p < PartCount; ++p)
        if (tally.energy[p] > 0.0f && attached_[p]) posed += momentum * tally.energy[p] / total;
    if (!ragdoll_ && posed >= kKnockdownNs) { // knocked down: the upper body goes over the legs, then the loop below adds the hit
        ragdoll(physics, glm::vec3(0.0f));
        for (int p = 0; p < PartCount; ++p)
            if (attached_[p] && !isLegPart(p)) physics.addVelocity(bodies_[p], dir * kKnockdownSpeed);
            else if (attached_[p] && isLower(p)) physics.addVelocity(bodies_[p], -dir * (kKnockdownSpeed * 0.4f)); // feet swept out: flat on its back
    }
    posed = 0.0f;
    for (int p = 0; p < PartCount; ++p) {
        if (tally.energy[p] <= 0.0f) continue;
        const float share = momentum * tally.energy[p] / total;
        if (ragdoll_ || !attached_[p]) { // simulated: push the body itself
            physics.addVelocity(bodies_[p], dir * std::min(kMaxKickSpeed, share * kKickSpeedPerNs));
            continue;
        }
        posed += share;
        const glm::vec3 at = tally.hitCount[p] > 0 ? tally.hitPosSum[p] / float(tally.hitCount[p]) : partCenter(Part(p), physics);
        // Spin about a joint as a push along the round where it passed would turn it: off-centre hits twist.
        const float rate = std::min(kMaxFlinchRate, share * kFlinchPerNs);
        auto spin = [&](const glm::vec3& joint) {
            const glm::vec3 axis = glm::cross(toLocal * (at - joint), local);
            const float l = glm::length(axis);
            return l > 1e-4f ? axis * (rate / l) : glm::vec3(0.0f);
        };
        if (!isLegPart(p)) // anything above the hips rocks the upper body; limbs pass on half
            addSpin(lean_.rate, spin(hip) * glm::vec3(1.0f, kTwistBoost, 1.0f) * (p == Torso || p == Head ? 1.0f : 0.5f));
        if (p != Torso) addSpin(flinch_[p].rate, spin(jointOf(p)));
    }
    shove_ += glm::vec2(dir.x, dir.z) * posed * kShovePerNs;
    if (const float v = glm::length(shove_); v > kMaxShove) shove_ *= kMaxShove / v; // back-to-back hits don't stack past it
    stagger_ = std::max(stagger_, std::min(kMaxStagger, posed * kStaggerPerNs));
}
void Zombie::draw(const Shader& shader, const Physics& physics) const {
    if (!hasBodies_) return;
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex_);
    shader.set("uBaseColor", glm::vec4(1.0f));
    shader.set("uEmissive", 1.0f);
    for (int p = 0; p < PartCount; ++p) {
        shader.set("uModel", physics.transform(bodies_[p]));
        glBindVertexArray(vaos_[p]);
        glDrawArrays(GL_TRIANGLES, 0, vertexCounts_[p]);
    }
    for (const Debris& d : debris_) { // meshed in part space; the body sits at the chunk's centre
        shader.set("uModel", physics.transform(d.body) * glm::translate(glm::mat4(1.0f), -d.offset));
        glBindVertexArray(d.vao);
        glDrawArrays(GL_TRIANGLES, 0, d.vertexCount);
    }
    glBindVertexArray(0);
    shader.set("uEmissive", 0.0f);
}

glm::vec3 Zombie::eyePosition(const Physics& physics) const {
    // Voxels 2-5 across and 8-9 up on the head's front face (the eye painted in the skin), a little in front of it.
    const glm::vec3 local((4.0f - 8.0f) * kVox, (9.0f - 8.0f) * kVox, 8.0f * kVox + 0.03f);
    return glm::vec3(physics.transform(bodies_[Head]) * glm::vec4(local, 1.0f));
}

glm::vec3 Zombie::partCenter(Part part, const Physics& physics) const {
    return glm::vec3(physics.transform(bodies_[part])[3]);
}
