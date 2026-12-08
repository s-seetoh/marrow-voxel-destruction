#include "Zombie.h"
#include "Shader.h"

#include <glm/gtc/matrix_transform.hpp>
#include <stb_image.h>
#include <stb_image_write.h>

#include <cstdint>
#include <stdexcept>
#include <vector>

namespace {

constexpr float kPx = 1.0f / 16.0f; // one skin pixel in world units; the character is 32 px tall
constexpr int kAtlasW = 48, kAtlasH = 68;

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

// 36 vertices per part (pos, normal, uv), boxes centred on the origin.
std::vector<float> buildMesh() {
    std::vector<float> v;
    for (int p = 0; p < Zombie::PartCount; ++p) {
        const PartDef& def = kParts[p];
        const glm::vec3 half = glm::vec3(def.size) * kPx * 0.5f;
        for (int f = 0; f < FaceCount; ++f) {
            const FaceBasis& b = kBasis[f];
            const glm::ivec2 fs = faceSize(Face(f), def.size);
            const float u0 = float(faceOffset(Face(f), def.size)), v0 = float(def.atlasRow);
            const glm::vec3 c = b.n * half[b.nAxis], r = b.r * half[b.rAxis], u = b.u * half[b.uAxis];
            // Corners as (pos, pixel-space uv): TL, BL, BR, TR. Counter-clockwise from outside.
            const glm::vec3 pos[4] = {c - r + u, c - r - u, c + r - u, c + r + u};
            const glm::vec2 uv[4] = {{u0, v0}, {u0, v0 + fs.y}, {u0 + fs.x, v0 + fs.y}, {u0 + fs.x, v0}};
            for (int i : {0, 1, 2, 0, 2, 3})
                v.insert(v.end(), {pos[i].x, pos[i].y, pos[i].z, b.n.x, b.n.y, b.n.z, uv[i].x / kAtlasW, uv[i].y / kAtlasH});
        }
    }
    return v;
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

    const std::vector<float> mesh = buildMesh();
    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(mesh.size() * sizeof(float)), mesh.data(), GL_STATIC_DRAW);
    const GLsizei stride = 8 * sizeof(float);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (void*)0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (void*)(3 * sizeof(float)));
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, (void*)(6 * sizeof(float)));
    for (GLuint i = 0; i < 3; ++i) glEnableVertexAttribArray(i);
    glBindVertexArray(0);
}

Zombie::~Zombie() {
    glDeleteTextures(1, &tex_);
    glDeleteBuffers(1, &vbo_);
    glDeleteVertexArrays(1, &vao_);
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
}

void Zombie::drive(Physics& physics, float time, float dt) {
    for (int p = 0; p < PartCount; ++p) {
        if (!attached_[p]) continue;
        const glm::mat4 m = poseWorld(Part(p), time);
        physics.moveKinematic(bodies_[p], glm::vec3(m[3]), glm::quat_cast(glm::mat3(m)), dt);
    }
}

bool Zombie::hit(Physics& physics, JPH::BodyID body, const glm::vec3& dir) {
    int part = -1;
    for (int p = 0; p < PartCount; ++p)
        if (bodies_[p] == body) part = p;
    if (part < 0) return false;

    std::uniform_real_distribution<float> spin(-8.0f, 8.0f);
    auto detach = [&](int p, float speed) {
        attached_[p] = false;
        physics.makeDynamic(bodies_[p], dir * speed + glm::vec3(0, 2, 0), {spin(rng_), spin(rng_), spin(rng_)});
    };

    if (!attached_[part]) {
        physics.addVelocity(bodies_[part], dir * 5.0f + glm::vec3(0, 1, 0)); // kick a loose limb
    } else if (part == Torso) {
        for (int p = 0; p < PartCount; ++p) // destroying the body drops everything still attached
            if (attached_[p]) detach(p, 3.0f);
    } else {
        detach(part, 6.0f);
    }
    return true;
}

void Zombie::draw(const Shader& shader, const Physics& physics) const {
    if (!hasBodies_) return;
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex_);
    shader.set("uBaseColor", glm::vec4(1.0f));
    shader.set("uEmissive", 1.0f);
    glBindVertexArray(vao_);
    for (int p = 0; p < PartCount; ++p) {
        shader.set("uModel", physics.transform(bodies_[p]));
        glDrawArrays(GL_TRIANGLES, p * 36, 36);
    }
    glBindVertexArray(0);
    shader.set("uEmissive", 0.0f);
}

glm::vec3 Zombie::partCenter(Part part, const Physics& physics) const {
    return glm::vec3(physics.transform(bodies_[part])[3]);
}
