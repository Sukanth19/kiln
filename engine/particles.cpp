#include "particles.h"

namespace kiln {

float Particles::random() {
    seed_ ^= seed_ << 13;
    seed_ ^= seed_ >> 17;
    seed_ ^= seed_ << 5;
    return float(seed_ >> 8) / float(1 << 24);
}

void Particles::emit(Vec3 at, const Burst& b) {
    const Vec3 forward = normalize(b.direction);
    for (int i = 0; i < b.count && all_.size() < kMax; ++i) {
        // Evenly spread over a sphere, then pulled towards the direction.
        const float y = 1 - 2 * random(), angle = 2 * kPi * random(), flat = std::sqrt(1 - y * y);
        const Vec3 any{flat * std::cos(angle), y, flat * std::sin(angle)};
        Particle p;
        p.position = at;
        p.velocity = normalize(lerp(forward, any, b.spread)) * (b.speed * (0.5f + 0.5f * random()));
        p.color = b.color;
        p.size = b.size * (0.6f + 0.8f * random());
        p.life = b.life * (0.6f + 0.4f * random());
        p.gravity = b.gravity;
        p.glow = b.glow;
        all_.push_back(p);
    }
}

void Particles::update(float dt) {
    const float drag = std::exp(-1.5f * dt);
    for (Particle& p : all_) {
        p.age += dt;
        p.velocity.y -= p.gravity * dt;
        p.velocity *= drag;
        p.position += p.velocity * dt;
    }
    std::erase_if(all_, [](const Particle& p) { return p.age >= p.life; });
}

}  // namespace kiln
