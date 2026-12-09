#pragma once
#include <glm/glm.hpp>
#include <iterator>
#include <vector>

class Particles;
class Physics;
class Zombie;

inline constexpr float kFloorTop = -0.5f, kFloorHalf = 5.0f; // the floor slab's top face and half width

// Approximate real-world figures for common loads; damage is scaled from the kinetic energy.
struct Caliber {
    const char* name;
    float velocity; // muzzle velocity, m/s
    float energy;   // muzzle energy, J
    constexpr float mass() const { return 2.0f * energy / (velocity * velocity); } // kg
};
inline constexpr Caliber kCalibers[] = {
    {"9x19mm", 360.0f, 500.0f},
    {"5.56x45mm", 940.0f, 1750.0f},
    {"7.62x39mm", 715.0f, 2100.0f},
    {".50 BMG", 890.0f, 18000.0f},
};
inline constexpr int kCaliberCount = int(std::size(kCalibers));

// One round in flight. World units are metres.
struct Projectile {
    glm::vec3 pos, prev, vel;
    glm::vec3 origin; // where it was fired, so the tracer never reaches back past the muzzle
    float energy;
    int caliber;
    bool alive = true;
};

// What the most recent round to hit the zombie did, for the Ballistics tab.
struct ShotLog {
    int caliber = -1;
    float energyIn = 0.0f, energyOut = 0.0f;
    int voxelsDestroyed = 0, fragments = 0, debris = 0;
};

Projectile fireRound(int caliber, const glm::vec3& origin, const glm::vec3& dir);

// Moves every round by dt under gravity, carving through the zombie (may be null) and stopping at the floor.
// fx (may be null) gets blood, bone chips and floor hits.
// Rounds that stop are marked dead but kept for one call so their last tracer segment can still be drawn.
void stepProjectiles(std::vector<Projectile>& rounds, float dt, Zombie* zombie, Physics& physics, ShotLog& log,
                     Particles* fx);
