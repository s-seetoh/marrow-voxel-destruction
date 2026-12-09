#include "Physics.h"

#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Constraints/SwingTwistConstraint.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>

#include <algorithm>
#include <thread>

namespace {

namespace ObjLayer {
constexpr JPH::ObjectLayer kStatic = 0;
constexpr JPH::ObjectLayer kMoving = 1;
} // namespace ObjLayer

namespace BPLayer {
constexpr JPH::BroadPhaseLayer kStatic(0);
constexpr JPH::BroadPhaseLayer kMoving(1);
} // namespace BPLayer

JPH::Vec3 toJ(const glm::vec3& v) { return JPH::Vec3(v.x, v.y, v.z); }
JPH::Quat toJ(const glm::quat& q) { return JPH::Quat(q.x, q.y, q.z, q.w); }

} // namespace

struct Physics::Layers {
    struct BroadPhase final : JPH::BroadPhaseLayerInterface {
        JPH::uint GetNumBroadPhaseLayers() const override { return 2; }
        JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer l) const override {
            return l == ObjLayer::kStatic ? BPLayer::kStatic : BPLayer::kMoving;
        }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
        const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer l) const override {
            return l == BPLayer::kStatic ? "static" : "moving";
        }
#endif
    };
    struct ObjectVsBroadPhase final : JPH::ObjectVsBroadPhaseLayerFilter {
        bool ShouldCollide(JPH::ObjectLayer o, JPH::BroadPhaseLayer b) const override {
            return o == ObjLayer::kMoving || b == BPLayer::kMoving;
        }
    };
    struct ObjectPair final : JPH::ObjectLayerPairFilter {
        bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override {
            return a == ObjLayer::kMoving || b == ObjLayer::kMoving;
        }
    };
    BroadPhase broadPhase;
    ObjectVsBroadPhase objectVsBroadPhase;
    ObjectPair objectPair;
};

Physics::Physics() {
    JPH::RegisterDefaultAllocator();
    JPH::Factory::sInstance = new JPH::Factory();
    JPH::RegisterTypes();

    layers_ = std::make_unique<Layers>();
    temp_ = std::make_unique<JPH::TempAllocatorImpl>(10 * 1024 * 1024);
    const int threads = std::max(1, int(std::thread::hardware_concurrency()) - 1);
    jobs_ = std::make_unique<JPH::JobSystemThreadPool>(JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers, threads);
    system_ = std::make_unique<JPH::PhysicsSystem>();
    system_->Init(1024, 0, 1024, 1024, layers_->broadPhase, layers_->objectVsBroadPhase, layers_->objectPair);
}

Physics::~Physics() {
    JPH::BodyIDVector ids;
    system_->GetBodies(ids);
    for (JPH::BodyID id : ids) remove(id);
    system_.reset();
    jobs_.reset();
    temp_.reset();
    JPH::UnregisterTypes();
    delete JPH::Factory::sInstance;
    JPH::Factory::sInstance = nullptr;
}

JPH::BodyInterface& Physics::bodies() const { return system_->GetBodyInterface(); }

JPH::BodyID Physics::addBox(const glm::vec3& halfExtents, const glm::vec3& pos, const glm::quat& rot,
                            JPH::EMotionType type) {
    const float convexRadius = std::min(0.02f, glm::min(halfExtents.x, glm::min(halfExtents.y, halfExtents.z)));
    JPH::BodyCreationSettings s(new JPH::BoxShape(toJ(halfExtents), convexRadius), JPH::RVec3(toJ(pos)), toJ(rot), type,
                                type == JPH::EMotionType::Static ? ObjLayer::kStatic : ObjLayer::kMoving);
    s.mAllowDynamicOrKinematic = type != JPH::EMotionType::Static;
    s.mFriction = 0.7f;
    s.mRestitution = 0.25f;
    return bodies().CreateAndAddBody(
        s, type == JPH::EMotionType::Static ? JPH::EActivation::DontActivate : JPH::EActivation::Activate);
}

void Physics::remove(JPH::BodyID id) {
    bodies().RemoveBody(id);
    bodies().DestroyBody(id);
}

void Physics::moveKinematic(JPH::BodyID id, const glm::vec3& pos, const glm::quat& rot, float dt) {
    bodies().MoveKinematic(id, JPH::RVec3(toJ(pos)), toJ(rot), dt);
}

void Physics::makeDynamic(JPH::BodyID id, const glm::vec3& linearVelocity, const glm::vec3& angularVelocity) {
    bodies().SetMotionType(id, JPH::EMotionType::Dynamic, JPH::EActivation::Activate);
    bodies().SetLinearAndAngularVelocity(id, toJ(linearVelocity), toJ(angularVelocity));
}

void Physics::makeKinematic(JPH::BodyID id) {
    bodies().SetMotionType(id, JPH::EMotionType::Kinematic, JPH::EActivation::Activate);
    bodies().SetLinearAndAngularVelocity(id, JPH::Vec3::sZero(), JPH::Vec3::sZero());
}

void Physics::addVelocity(JPH::BodyID id, const glm::vec3& delta) {
    bodies().SetLinearVelocity(id, bodies().GetLinearVelocity(id) + toJ(delta));
    bodies().ActivateBody(id);
}

glm::mat4 Physics::transform(JPH::BodyID id) const {
    const JPH::RMat44 m = bodies().GetWorldTransform(id);
    glm::mat4 out;
    for (int c = 0; c < 4; ++c) {
        const JPH::Vec4 col = c < 3 ? m.GetColumn4(c) : JPH::Vec4(JPH::Vec3(m.GetTranslation()), 1.0f);
        out[c] = glm::vec4(col.GetX(), col.GetY(), col.GetZ(), col.GetW());
    }
    return out;
}


JPH::Constraint* Physics::addJoint(JPH::BodyID a, JPH::BodyID b, const SwingTwistJoint& j) {
    JPH::SwingTwistConstraintSettings s;
    s.mSpace = JPH::EConstraintSpace::LocalToBodyCOM; // boxes: centre of mass = local origin
    s.mPosition1 = JPH::RVec3(toJ(j.pivotA));
    s.mPosition2 = JPH::RVec3(toJ(j.pivotB));
    // Bending a's frame lets an asymmetric range (an elbow) sit inside Jolt's symmetric swing cone.
    const glm::quat bend = glm::angleAxis(j.restBend, glm::cross(j.twistAxis, j.planeAxis));
    s.mTwistAxis1 = toJ(bend * j.twistAxis);
    s.mPlaneAxis1 = toJ(bend * j.planeAxis);
    s.mTwistAxis2 = toJ(j.twistAxis);
    s.mPlaneAxis2 = toJ(j.planeAxis);
    s.mNormalHalfConeAngle = j.normalCone;
    s.mPlaneHalfConeAngle = j.planeCone;
    s.mTwistMinAngle = j.twistMin;
    s.mTwistMaxAngle = j.twistMax;
    JPH::TwoBodyConstraint* joint = bodies().CreateConstraint(&s, a, b);
    system_->AddConstraint(joint); // the system keeps it alive until removeJoint()
    return joint;
}

void Physics::removeJoint(JPH::Constraint* joint) { system_->RemoveConstraint(joint); }

void Physics::setCollisionGroup(JPH::BodyID id, const JPH::GroupFilter* filter, uint32_t group, uint32_t subGroup) {
    bodies().SetCollisionGroup(id, JPH::CollisionGroup(filter, group, subGroup));
}

void Physics::step(float dt) { system_->Update(dt, 1, temp_.get(), jobs_.get()); }
