#pragma once
#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/Body/MotionType.h>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <memory>
#include <optional>

namespace JPH {
class PhysicsSystem;
class TempAllocatorImpl;
class JobSystemThreadPool;
class BodyInterface;
} // namespace JPH

// Thin wrapper over Jolt: box bodies, ray casts and fixed-step simulation, in glm types.
class Physics {
public:
    Physics();
    ~Physics();
    Physics(const Physics&) = delete;
    Physics& operator=(const Physics&) = delete;

    // Kinematic bodies may later be switched to dynamic with makeDynamic().
    JPH::BodyID addBox(const glm::vec3& halfExtents, const glm::vec3& pos, const glm::quat& rot, JPH::EMotionType type);
    void remove(JPH::BodyID id);
    void moveKinematic(JPH::BodyID id, const glm::vec3& pos, const glm::quat& rot, float dt);
    void makeDynamic(JPH::BodyID id, const glm::vec3& linearVelocity, const glm::vec3& angularVelocity);
    void addVelocity(JPH::BodyID id, const glm::vec3& delta);
    glm::mat4 transform(JPH::BodyID id) const;

    // First body hit by the ray, if any.
    std::optional<JPH::BodyID> castRay(const glm::vec3& origin, const glm::vec3& dir, float maxDist) const;

    void step(float dt);

private:
    JPH::BodyInterface& bodies() const;

    struct Layers; // broad-phase / object layer filters
    std::unique_ptr<Layers> layers_;
    std::unique_ptr<JPH::TempAllocatorImpl> temp_;
    std::unique_ptr<JPH::JobSystemThreadPool> jobs_;
    std::unique_ptr<JPH::PhysicsSystem> system_;
};
