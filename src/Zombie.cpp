#include "Zombie.h"
#include "Shader.h"

#include <glm/gtc/matrix_transform.hpp>
#include <stb_image.h>
#include <stb_image_write.h>

#include <algorithm>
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
};

const PartDef kParts[Zombie::PartCount] = {
    {{8, 8, 8}, {0, 28, 0}, {0, 24, 0}, 0},     // Head
    {{8, 12, 4}, {0, 18, 0}, {0, 12, 0}, 8},    // Torso
    {{4, 12, 4}, {-6, 18, 0}, {-6, 22, 0}, 20}, // ArmL
    {{4, 12, 4}, {6, 18, 0}, {6, 22, 0}, 32},   // ArmR
    {{4, 12, 4}, {-2, 6, 0}, {-2, 12, 0}, 44},  // LegL
    {{4, 12, 4}, {2, 6, 0}, {2, 12, 0}, 56},    // LegR
};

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
        const PartDef& def = kParts[p];
        for (int f = 0; f < FaceCount; ++f) {
            const glm::ivec2 fs = faceSize(Face(f), def.size);
            for (int y = 0; y < fs.y; ++y)
                for (int x = 0; x < fs.x; ++x) {
                    const Px px = paint(p, Face(f), x, y);
                    // Per-pixel brightness jitter so flat colours read as grime.
                    uint32_t h = uint32_t(x * 73856093) ^ uint32_t(y * 19349663) ^ uint32_t((p * 8 + f) * 83492791);
                    h = (h ^ (h >> 13)) * 0x5bd1e995u;
                    const float jitter = px.glow ? 1.0f : 0.88f + 0.2f * float((h >> 8) & 255) / 255.0f;
                    const glm::vec3 c = glm::clamp(px.c * jitter, 0.0f, 255.0f);
                    uint8_t* out = &rgba[((def.atlasRow + y) * kAtlasW + faceOffset(Face(f), def.size) + x) * 4];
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
uint8_t layerAt(int part, glm::ivec3 v, glm::ivec3 dims) {
    const int x = v.x, y = v.y, z = v.z;
    const glm::ivec3 hi = dims - 1 - v;
    if (std::min({x, y, z, hi.x, hi.y, hi.z}) == 0) return Zombie::Skin;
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
        const bool leg = part == Zombie::LegL || part == Zombie::LegR;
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

// How each layer takes a round. Passing one voxel costs max(minLoss, energy * drag): a floor for slow rounds,
// plus drag so fast, heavy rounds dump more energy per voxel. A voxel breaks once it has absorbed durability.
// Tuned so a 9mm stops in ~35 cm of muscle and often stays inside the skull, while rifle rounds exit.
struct LayerStats {
    float minLoss, drag, durability; // J, fraction, J
};
const LayerStats kLayerStats[] = {
    {0.0f, 0.0f, 0.0f},        // Empty
    {20.0f, 0.03f, 30.0f},     // Skin
    {40.0f, 0.06f, 60.0f},     // Muscle
    {150.0f, 0.15f, 400.0f},   // Bone: hardest to get through and to break
    {25.0f, 0.04f, 40.0f},     // Organ
};
constexpr float kCavityScale = 0.6f; // wound radius in voxels per sqrt(deposited J / 40)
constexpr float kMaxCavity = 4.0f;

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
glm::quat poseRotation(int part, float t) {
    const glm::vec3 X(1, 0, 0), Z(0, 0, 1);
    switch (part) {
    case Zombie::Head:
        return glm::angleAxis(glm::radians(12.0f) + 0.05f * std::sin(0.9f * t), Z) *
               glm::angleAxis(glm::radians(8.0f + 4.0f * std::sin(0.7f * t)), X);
    case Zombie::ArmR: return glm::angleAxis(glm::radians(-80.0f + 6.0f * std::sin(1.3f * t)), X);
    case Zombie::ArmL:
        return glm::angleAxis(glm::radians(-30.0f + 12.0f * std::sin(1.1f * t + 1.0f)), X) *
               glm::angleAxis(glm::radians(-8.0f), Z);
    default: return glm::quat(1, 0, 0, 0);
    }
}

} // namespace

Zombie::Zombie(const std::string& skinPath) {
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

    glGenVertexArrays(PartCount, vaos_.data());
    glGenBuffers(PartCount, vbos_.data());
    fillVoxels();
    for (int p = 0; p < PartCount; ++p) {
        glBindVertexArray(vaos_[p]);
        glBindBuffer(GL_ARRAY_BUFFER, vbos_[p]);
        const GLsizei stride = kVertexFloats * sizeof(float);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (void*)0);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (void*)(3 * sizeof(float)));
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, (void*)(6 * sizeof(float)));
        glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, stride, (void*)(8 * sizeof(float)));
        for (GLuint i = 0; i < 4; ++i) glEnableVertexAttribArray(i);
        rebuildMesh(p);
    }
    glBindVertexArray(0);
}

void Zombie::fillVoxels() {
    for (int p = 0; p < PartCount; ++p) {
        const glm::ivec3 dims = voxelDims(p);
        voxels_[p].resize(size_t(dims.x) * dims.y * dims.z);
        damage_[p].assign(voxels_[p].size(), 0.0f);
        for (int z = 0; z < dims.z; ++z)
            for (int y = 0; y < dims.y; ++y)
                for (int x = 0; x < dims.x; ++x) voxels_[p][voxelIndex({x, y, z}, dims)] = layerAt(p, {x, y, z}, dims);
    }
}

Zombie::~Zombie() {
    glDeleteTextures(1, &tex_);
    glDeleteBuffers(PartCount, vbos_.data());
    glDeleteVertexArrays(PartCount, vaos_.data());
}

// Emits every voxel face whose neighbour is empty. Faces on the part's outer surface sample the skin atlas
// (each skin pixel covers 2x2 voxels); faces exposed inside the part show their layer's material.
void Zombie::rebuildMesh(int p) {
    const PartDef& def = kParts[p];
    const glm::ivec3 dims = voxelDims(p);
    const std::vector<uint8_t>& vox = voxels_[p];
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
                    const float u0 = float(faceOffset(Face(f), def.size)) + col * 0.5f, v0 = float(def.atlasRow) + row * 0.5f;

                    const glm::vec3 c = centre + b.n * (kVox * 0.5f), r = b.r * (kVox * 0.5f), u = b.u * (kVox * 0.5f);
                    // Corners TL, BL, BR, TR, counter-clockwise from outside.
                    const glm::vec3 pos[4] = {c - r + u, c - r - u, c + r - u, c + r + u};
                    const glm::vec2 uv[4] = {{u0, v0}, {u0, v0 + 0.5f}, {u0 + 0.5f, v0 + 0.5f}, {u0 + 0.5f, v0}};
                    for (int i : {0, 1, 2, 0, 2, 3})
                        mesh.insert(mesh.end(), {pos[i].x, pos[i].y, pos[i].z, b.n.x, b.n.y, b.n.z, uv[i].x / kAtlasW,
                                                 uv[i].y / kAtlasH, look.r, look.g, look.b, look.a});
                }
            }
    glBindBuffer(GL_ARRAY_BUFFER, vbos_[p]);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(mesh.size() * sizeof(float)), mesh.data(), GL_DYNAMIC_DRAW);
    vertexCounts_[p] = GLsizei(mesh.size() / kVertexFloats);
}

void Zombie::setLayerVisible(Layer layer, bool visible) {
    if (layer == Empty || layerVisible_[layer] == visible) return;
    layerVisible_[layer] = visible;
    for (int p = 0; p < PartCount; ++p) rebuildMesh(p);
}

bool Zombie::exportDefaultSkin(const std::string& path) {
    const std::vector<uint8_t> skin = makeDefaultSkin();
    return stbi_write_png(path.c_str(), kAtlasW, kAtlasH, 4, skin.data(), kAtlasW * 4) != 0;
}

glm::mat4 Zombie::poseWorld(Part part, float time) const {
    const PartDef& def = kParts[part];
    const glm::mat4 root = glm::rotate(glm::translate(glm::mat4(1), {0, -0.5f, 0}), -0.35f, {0, 1, 0});
    return root * glm::translate(glm::mat4(1), def.pivot * kPx) * glm::mat4_cast(poseRotation(part, time)) *
           glm::translate(glm::mat4(1), (def.center - def.pivot) * kPx);
}

void Zombie::reset(Physics& physics, float time) {
    if (hasBodies_)
        for (JPH::BodyID id : bodies_) physics.remove(id);
    for (int p = 0; p < PartCount; ++p) {
        const glm::mat4 m = poseWorld(Part(p), time);
        bodies_[p] = physics.addBox(glm::vec3(kParts[p].size) * kPx * 0.5f, glm::vec3(m[3]), glm::quat_cast(glm::mat3(m)),
                                    JPH::EMotionType::Kinematic);
        attached_[p] = true;
    }
    hasBodies_ = true;
    fillVoxels();
    for (int p = 0; p < PartCount; ++p) rebuildMesh(p);
}

void Zombie::drive(Physics& physics, float time, float dt) {
    for (int p = 0; p < PartCount; ++p) {
        if (!attached_[p]) continue;
        const glm::mat4 m = poseWorld(Part(p), time);
        physics.moveKinematic(bodies_[p], glm::vec3(m[3]), glm::quat_cast(glm::mat3(m)), dt);
    }
}

bool Zombie::hitVoxel(int p, glm::ivec3 v, float& energy, int& destroyed) {
    const glm::ivec3 dims = voxelDims(p);
    std::vector<uint8_t>& vox = voxels_[p];
    std::vector<float>& dmg = damage_[p];
    auto breakVoxel = [&](size_t i) {
        vox[i] = Empty;
        ++destroyed;
    };

    const size_t i = voxelIndex(v, dims);
    const LayerStats& st = kLayerStats[vox[i]];
    const float loss = std::max(st.minLoss, energy * st.drag);
    const bool passes = energy > loss;
    const float deposit = passes ? loss : energy;
    energy -= deposit;
    if (passes) {
        breakVoxel(i);
    } else if ((dmg[i] += deposit) >= st.durability) {
        breakVoxel(i); // the round stopped here, but what it left behind still broke the voxel
    }

    // Wound cavity: the deposited energy damages nearby voxels, falling off with distance.
    const float radius = std::min(kMaxCavity, kCavityScale * std::sqrt(deposit / 40.0f));
    const int r = int(radius);
    for (int z = v.z - r; z <= v.z + r; ++z)
        for (int y = v.y - r; y <= v.y + r; ++y)
            for (int x = v.x - r; x <= v.x + r; ++x) {
                const glm::ivec3 n(x, y, z);
                if (n == v || glm::any(glm::lessThan(n, glm::ivec3(0))) || glm::any(glm::greaterThanEqual(n, dims))) continue;
                const float dist = glm::length(glm::vec3(n - v));
                const size_t ni = voxelIndex(n, dims);
                if (dist > radius || vox[ni] == Empty) continue;
                if ((dmg[ni] += deposit * (1.0f - dist / (radius + 1.0f))) >= kLayerStats[vox[ni]].durability) breakVoxel(ni);
            }
    return passes;
}

Zombie::Impact Zombie::impact(const Physics& physics, const glm::vec3& a, const glm::vec3& b, float& energy) {
    Impact out;
    if (!hasBodies_ || energy <= 0.0f) return out;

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

    std::array<bool, PartCount> dirty{};
    for (const Crossing& c : crossings) {
        // Amanatides-Woo voxel walk from entry to exit.
        const glm::ivec3 dims = voxelDims(c.part);
        const glm::vec3 d = c.b - c.a;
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
                if (!hitVoxel(c.part, v, energy, out.voxelsDestroyed)) {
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
    for (int p = 0; p < PartCount; ++p)
        if (dirty[p]) rebuildMesh(p);
    return out;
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
    glBindVertexArray(0);
    shader.set("uEmissive", 0.0f);
}

glm::vec3 Zombie::partCenter(Part part, const Physics& physics) const {
    return glm::vec3(physics.transform(bodies_[part])[3]);
}
