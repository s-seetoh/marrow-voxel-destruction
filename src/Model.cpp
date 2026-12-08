#include "Model.h"
#include "Shader.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <tiny_gltf.h>

#include <cstdio>
#include <limits>
#include <stdexcept>

namespace {

constexpr int kMaxNodeDepth = 64; // guards against cyclic node graphs in malformed files

// Byte offset of an accessor's data in its GL buffer, after checking it stays inside the buffer.
template <class T>
const T& at(const std::vector<T>& v, int i, const char* what) {
    if (i < 0 || size_t(i) >= v.size()) throw std::runtime_error(std::string("invalid ") + what + " index");
    return v[i];
}

size_t accessorOffset(const tinygltf::Model& m, const tinygltf::Accessor& a) {
    if (a.sparse.isSparse) throw std::runtime_error("sparse accessors are not supported"); // shortcut: add when a model needs them
    const tinygltf::BufferView& bv = at(m.bufferViews, a.bufferView, "bufferView");
    at(m.buffers, bv.buffer, "buffer");
    const int stride = a.ByteStride(bv);
    const size_t elem = size_t(tinygltf::GetComponentSizeInBytes(a.componentType)) *
                        size_t(tinygltf::GetNumComponentsInType(a.type));
    if (stride <= 0 || elem == 0) throw std::runtime_error("accessor with invalid type or stride");
    const size_t offset = bv.byteOffset + a.byteOffset;
    const size_t end = a.count == 0 ? offset : offset + (a.count - 1) * size_t(stride) + elem;
    if (end > bv.byteOffset + bv.byteLength || end > m.buffers[bv.buffer].data.size())
        throw std::runtime_error("accessor reads past the end of its buffer");
    return offset;
}

glm::mat4 localTransform(const tinygltf::Node& n) {
    if (n.matrix.size() == 16) return glm::make_mat4(n.matrix.data());
    glm::mat4 t(1.0f);
    if (n.translation.size() == 3) t = glm::translate(t, glm::vec3(glm::make_vec3(n.translation.data())));
    if (n.rotation.size() == 4)
        t *= glm::mat4_cast(glm::quat(float(n.rotation[3]), float(n.rotation[0]), float(n.rotation[1]), float(n.rotation[2])));
    if (n.scale.size() == 3) t = glm::scale(t, glm::vec3(glm::make_vec3(n.scale.data())));
    return t;
}

GLuint uploadTexture(const tinygltf::Model& m, const tinygltf::Texture& tex, bool srgb) {
    if (tex.source < 0 || size_t(tex.source) >= m.images.size()) return 0;
    const tinygltf::Image& img = m.images[tex.source];
    if (img.image.empty() || img.bits != 8) return 0; // shortcut: 16-bit images fall back to white
    static const GLenum formats[] = {GL_RED, GL_RG, GL_RGB, GL_RGBA};
    static const GLenum srgbFormats[] = {GL_R8, GL_RG8, GL_SRGB8, GL_SRGB8_ALPHA8};
    static const GLenum linearFormats[] = {GL_R8, GL_RG8, GL_RGB8, GL_RGBA8};
    const GLenum* internal = srgb ? srgbFormats : linearFormats;
    if (img.component < 1 || img.component > 4) return 0;

    GLuint id;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, internal[img.component - 1], img.width, img.height, 0,
                 formats[img.component - 1], GL_UNSIGNED_BYTE, img.image.data());
    glGenerateMipmap(GL_TEXTURE_2D);

    GLint wrapS = GL_REPEAT, wrapT = GL_REPEAT, minF = GL_LINEAR_MIPMAP_LINEAR, magF = GL_LINEAR;
    if (tex.sampler >= 0 && size_t(tex.sampler) < m.samplers.size()) {
        const tinygltf::Sampler& s = m.samplers[tex.sampler];
        wrapS = s.wrapS; // glTF uses the GL enum values directly
        wrapT = s.wrapT;
        if (s.minFilter > 0) minF = s.minFilter;
        if (s.magFilter > 0) magF = s.magFilter;
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrapS);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrapT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, minF);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, magF);
    return id;
}

} // namespace

GLuint makeWhiteTexture() {
    const unsigned char white[4] = {255, 255, 255, 255};
    GLuint id;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, white);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    return id;
}

Model::Model(const std::string& path) {
    tinygltf::Model m;
    tinygltf::TinyGLTF loader;
    std::string err, warn;
    const bool binary = path.size() >= 4 && path.compare(path.size() - 4, 4, ".glb") == 0;
    const bool ok = binary ? loader.LoadBinaryFromFile(&m, &err, &warn, path)
                           : loader.LoadASCIIFromFile(&m, &err, &warn, path);
    if (!warn.empty()) std::fprintf(stderr, "glTF warning: %s\n", warn.c_str());
    if (!ok) throw std::runtime_error("Failed to load " + path + ": " + err);
    if (m.scenes.empty()) throw std::runtime_error(path + " has no scene");

    whiteTex_ = makeWhiteTexture();

    for (const tinygltf::Buffer& b : m.buffers) {
        GLuint id;
        glGenBuffers(1, &id);
        glBindBuffer(GL_ARRAY_BUFFER, id);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(b.data.size()), b.data.data(), GL_STATIC_DRAW);
        buffers_.push_back(id);
    }

    // Colour textures are sRGB; data textures (metallic-roughness) must stay linear.
    std::vector<bool> linear(m.textures.size(), false);
    for (const tinygltf::Material& mat : m.materials) {
        const int i = mat.pbrMetallicRoughness.metallicRoughnessTexture.index;
        if (i >= 0 && size_t(i) < linear.size()) linear[i] = true;
    }
    for (size_t i = 0; i < m.textures.size(); ++i) textures_.push_back(uploadTexture(m, m.textures[i], !linear[i]));

    auto texture = [&](int i) { return i >= 0 && size_t(i) < textures_.size() ? textures_[i] : 0u; };
    for (const tinygltf::Material& mat : m.materials) {
        Material out;
        const auto& pbr = mat.pbrMetallicRoughness;
        if (pbr.baseColorFactor.size() == 4) out.baseColor = glm::vec4(glm::make_vec4(pbr.baseColorFactor.data()));
        // shortcut: assumes TEXCOORD_0 for every texture (texCoord ignored).
        out.baseColorTex = texture(pbr.baseColorTexture.index);
        out.metallic = float(pbr.metallicFactor);
        out.roughness = float(pbr.roughnessFactor);
        out.metallicRoughnessTex = texture(pbr.metallicRoughnessTexture.index);
        out.doubleSided = mat.doubleSided;
        materials_.push_back(out);
    }

    // Upload every primitive once; meshPrims maps a mesh index to its primitive indices.
    std::vector<std::vector<int>> meshPrims(m.meshes.size());
    for (size_t mi = 0; mi < m.meshes.size(); ++mi) {
        for (const tinygltf::Primitive& p : m.meshes[mi].primitives) {
            auto pos = p.attributes.find("POSITION");
            if (pos == p.attributes.end()) continue;

            Primitive out;
            out.mode = p.mode < 0 ? GL_TRIANGLES : GLenum(p.mode);
            out.material = p.material;
            glGenVertexArrays(1, &out.vao);
            glBindVertexArray(out.vao);

            const struct { const char* name; GLuint loc; } attribs[] = {{"POSITION", 0}, {"NORMAL", 1}, {"TEXCOORD_0", 2}};
            for (const auto& attr : attribs) {
                auto it = p.attributes.find(attr.name);
                if (it == p.attributes.end()) continue; // missing attributes use the constant set in draw()
                const tinygltf::Accessor& a = at(m.accessors, it->second, "accessor");
                const size_t offset = accessorOffset(m, a);
                const tinygltf::BufferView& bv = m.bufferViews[a.bufferView];
                glBindBuffer(GL_ARRAY_BUFFER, buffers_[bv.buffer]);
                glVertexAttribPointer(attr.loc, tinygltf::GetNumComponentsInType(a.type), GLenum(a.componentType),
                                      a.normalized ? GL_TRUE : GL_FALSE, a.ByteStride(bv), (const void*)offset);
                glEnableVertexAttribArray(attr.loc);
            }

            if (p.indices >= 0) {
                const tinygltf::Accessor& a = at(m.accessors, p.indices, "accessor");
                out.indexOffset = accessorOffset(m, a);
                out.indexType = GLenum(a.componentType);
                out.count = GLsizei(a.count);
                glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffers_[m.bufferViews[a.bufferView].buffer]);
            } else {
                out.count = GLsizei(at(m.accessors, pos->second, "accessor").count);
            }
            glBindVertexArray(0);
            meshPrims[mi].push_back(int(primitives_.size()));
            primitives_.push_back(out);
        }
    }

    // Walk the default scene, flattening the hierarchy into draw calls and accumulating bounds.
    boundsMin = glm::vec3(std::numeric_limits<float>::max());
    boundsMax = glm::vec3(-std::numeric_limits<float>::max());
    auto visit = [&](auto&& self, int nodeIndex, const glm::mat4& parent, int depth) -> void {
        if (depth > kMaxNodeDepth) throw std::runtime_error("node hierarchy too deep (cycle?)");
        const tinygltf::Node& n = at(m.nodes, nodeIndex, "node");
        const glm::mat4 world = parent * localTransform(n);
        if (n.mesh >= 0) {
            at(m.meshes, n.mesh, "mesh");
            for (int prim : meshPrims[n.mesh]) draws_.push_back({prim, world});
            for (const tinygltf::Primitive& p : m.meshes[n.mesh].primitives) {
                auto pos = p.attributes.find("POSITION");
                if (pos == p.attributes.end()) continue;
                const tinygltf::Accessor& a = at(m.accessors, pos->second, "accessor");
                if (a.minValues.size() != 3 || a.maxValues.size() != 3) continue;
                for (int c = 0; c < 8; ++c) {
                    const glm::vec3 corner(c & 1 ? a.maxValues[0] : a.minValues[0], c & 2 ? a.maxValues[1] : a.minValues[1],
                                           c & 4 ? a.maxValues[2] : a.minValues[2]);
                    const glm::vec3 w = glm::vec3(world * glm::vec4(corner, 1.0f));
                    boundsMin = glm::min(boundsMin, w);
                    boundsMax = glm::max(boundsMax, w);
                }
            }
        }
        for (int child : n.children) self(self, child, world, depth + 1);
    };
    const int scene = m.defaultScene >= 0 ? m.defaultScene : 0;
    for (int root : at(m.scenes, scene, "scene").nodes) visit(visit, root, glm::mat4(1.0f), 0);
    if (draws_.empty()) throw std::runtime_error(path + " has nothing to draw");
    if (boundsMin.x > boundsMax.x) boundsMin = boundsMax = glm::vec3(0.0f);

    std::printf("Loaded %s: %zu primitives, %zu materials, %zu textures\n", path.c_str(), primitives_.size(),
                materials_.size(), textures_.size());
}

Model::~Model() {
    for (const Primitive& p : primitives_) glDeleteVertexArrays(1, &p.vao);
    glDeleteBuffers(GLsizei(buffers_.size()), buffers_.data());
    glDeleteTextures(GLsizei(textures_.size()), textures_.data()); // zeros are ignored by GL
    glDeleteTextures(1, &whiteTex_);
}

void Model::draw(const Shader& shader, const glm::mat4& transform) const {
    glActiveTexture(GL_TEXTURE0);
    for (const DrawCall& d : draws_) {
        const Primitive& p = primitives_[d.primitive];
        const Material* mat = p.material >= 0 && size_t(p.material) < materials_.size() ? &materials_[p.material] : nullptr;

        shader.set("uModel", transform * d.world);
        shader.set("uBaseColor", mat ? mat->baseColor : glm::vec4(1.0f));
        shader.set("uMetallic", mat ? mat->metallic : 1.0f);
        shader.set("uRoughness", mat ? mat->roughness : 1.0f);
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, mat && mat->metallicRoughnessTex ? mat->metallicRoughnessTex : whiteTex_);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, mat && mat->baseColorTex ? mat->baseColorTex : whiteTex_);
        if (mat && mat->doubleSided) glDisable(GL_CULL_FACE);

        // Values used when a primitive has no NORMAL / TEXCOORD_0 array.
        glVertexAttrib3f(1, 0.0f, 1.0f, 0.0f);
        glVertexAttrib2f(2, 0.0f, 0.0f);

        glBindVertexArray(p.vao);
        if (p.indexType) glDrawElements(p.mode, p.count, p.indexType, (const void*)p.indexOffset);
        else glDrawArrays(p.mode, 0, p.count);

        if (mat && mat->doubleSided) glEnable(GL_CULL_FACE);
    }
    glBindVertexArray(0);
}
