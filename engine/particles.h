#pragma once
#include "vec_math.h"
#include <cstdint>
#include <vector>

namespace kiln {

/// How a puff of particles starts out.
struct Burst {
    int count = 16;
    Vec3 color{0.9f, 0.9f, 0.9f};
    Vec3 direction{0, 1, 0};
    float spread = 1;    // 0 all go one way, 1 in every direction
    float speed = 3;     // the fastest, others are up to half as slow
    float size = 0.12f;  // radius, in units
    float life = 0.8f;   // seconds
    float gravity = 6;   // negative rises
    bool glow = false;   // shines, instead of being like dust
};

struct Particle {
    Vec3 position, velocity, color;
    float size, life, gravity;
    bool glow;
    float age = 0;
};

/// Small things that nothing collides with. They are only for the eye, so
/// rules and physics never depend on them.
class Particles {
public:
    static constexpr size_t kMax = 4000;

    /// With no room left, the rest of the burst is skipped.
    void emit(Vec3 at, const Burst& burst);
    void update(float dt);
    const std::vector<Particle>& all() const { return all_; }

private:
    float random();  // 0 to 1
    std::vector<Particle> all_;
    uint32_t seed_ = 2463534242u;
};

/// Keeps emitting, `rate` particles per second.
struct Emitter {
    Burst burst;
    float rate = 30;
    float due = 0;
};

}  // namespace kiln
