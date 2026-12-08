#pragma once
#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/Body/MotionType.h>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <cstdint>
#include <memory>

namespace JPH {
class PhysicsSystem;
class TempAllocatorImpl;
class JobSystemThreadPool;
class BodyInterface;
class Constraint;
class GroupFilter;
} // namespace JPH

// Thin wrapper over Jolt: box bodies, ball joints and fixed-step simulation, in glm types.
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
    void makeKinematic(JPH::BodyID id); // stops it and hands it back to moveKinematic()
    void addVelocity(JPH::BodyID id, const glm::vec3& delta);
    glm::mat4 transform(JPH::BodyID id) const;

    // Ball joint holding two dynamic bodies together at a world-space point (free rotation, like a ragdoll).
    JPH::Constraint* addBallJoint(JPH::BodyID a, JPH::BodyID b, const glm::vec3& pivot);
    void removeJoint(JPH::Constraint* joint);
    // Bodies whose groups the filter says not to collide pass through each other (jointed neighbours).
    // A null filter collides with everything.
    void setCollisionGroup(JPH::BodyID id, const JPH::GroupFilter* filter, uint32_t group, uint32_t subGroup);

    void step(float dt);

private:
    JPH::BodyInterface& bodies() const;

    struct Layers; // broad-phase / object layer filters
    std::unique_ptr<Layers> layers_;
    std::unique_ptr<JPH::TempAllocatorImpl> temp_;
    std::unique_ptr<JPH::JobSystemThreadPool> jobs_;
    std::unique_ptr<JPH::PhysicsSystem> system_;
};
