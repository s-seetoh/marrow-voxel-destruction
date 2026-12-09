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

// A limited joint between two bodies, given in each body's local space (box centre = origin). At rest the
// twist axis of both bodies line up; b may swing away from it by up to normalCone (towards/away from the
// plane axis's normal) and planeCone (towards the plane axis), and twist about it within [twistMin, twistMax].
struct SwingTwistJoint {
    glm::vec3 pivotA, pivotB;
    glm::vec3 twistAxis, planeAxis; // same in both bodies' local spaces at rest
    float normalCone, planeCone, twistMin, twistMax; // radians
    float restBend = 0.0f; // radians: b's rest pose is swung this far towards the plane axis (a bent elbow)
};

// Thin wrapper over Jolt: box bodies, ragdoll joints and fixed-step simulation, in glm types.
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

    JPH::Constraint* addJoint(JPH::BodyID a, JPH::BodyID b, const SwingTwistJoint& joint);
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
