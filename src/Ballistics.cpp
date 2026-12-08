#include "Ballistics.h"
#include "Zombie.h"

#include <algorithm>
#include <cmath>

namespace {
constexpr glm::vec3 kGravity(0.0f, -9.81f, 0.0f);
constexpr float kFloorY = -0.5f, kFloorHalf = 5.0f; // top of the floor slab
constexpr float kMaxRange = 300.0f;
} // namespace

Projectile fireRound(int caliber, const glm::vec3& origin, const glm::vec3& dir) {
    const Caliber& c = kCalibers[caliber];
    return {origin, origin, glm::normalize(dir) * c.velocity, origin, c.energy, caliber};
}

void stepProjectiles(std::vector<Projectile>& rounds, float dt, Zombie* zombie, Physics& physics, ShotLog& log) {
    std::erase_if(rounds, [](const Projectile& r) { return !r.alive; });
    for (Projectile& r : rounds) {
        r.prev = r.pos;
        glm::vec3 end = r.pos + r.vel * dt + 0.5f * kGravity * dt * dt;
        r.vel += kGravity * dt;

        // Clip the step at the floor so nothing behind it gets hit.
        bool hitsFloor = false;
        if (r.pos.y >= kFloorY && end.y < kFloorY) {
            const glm::vec3 p = glm::mix(r.pos, end, (r.pos.y - kFloorY) / (r.pos.y - end.y));
            if (std::abs(p.x) <= kFloorHalf && std::abs(p.z) <= kFloorHalf) {
                end = p;
                hitsFloor = true;
            }
        }

        if (zombie) {
            const float energyIn = r.energy;
            const Zombie::Impact hit = zombie->impact(physics, r.pos, end, r.energy);
            if (hit.hit) {
                log = {r.caliber, energyIn, r.energy, hit.voxelsDestroyed, hit.fragments};
                if (r.energy <= 0.0f) {
                    r.pos = glm::mix(r.pos, end, hit.t);
                    r.alive = false;
                    continue;
                }
                r.vel *= std::sqrt(r.energy / energyIn); // kinetic energy ~ v^2
            }
        }
        r.pos = end;
        if (hitsFloor || glm::length(r.pos) > kMaxRange) r.alive = false;
    }
}
