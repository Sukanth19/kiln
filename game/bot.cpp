#include "bot.h"

using namespace kiln;

PlayerInput Bot::think(World& world) {
    if (falls_ != world.falls) {  // back at the start
        falls_ = world.falls;
        next_ = 0;
        boarding_ = false;
    }
    if (next_ >= world.waypoints.size()) return {};

    const Waypoint& w = world.waypoints[next_];
    Vec3 position = world.registry.get<Transform>(world.player).position;
    Vec3 velocity = horizontal(world.registry.get<RigidBody>(world.player).velocity);
    Vec3 target = w.position;
    PlayerInput input;

    if (w.kind == Waypoint::Kind::Board || w.kind == Waypoint::Kind::Ride) {
        // Both depend on the moving platform nearest to the waypoint.
        Vec3 platform, platformVelocity;
        float best = 1e30f, rest = 0;
        world.registry.each<Transform, RigidBody, Mover>([&](Entity e, Transform& t, RigidBody& b, Mover& m) {
            if (world.registry.has<Hazard>(e)) return;
            float d = std::min(length(m.from - w.position), length(m.to - w.position));
            if (d < best) { best = d; platform = t.position; platformVelocity = b.velocity; rest = m.rest; }
        });
        bool docked = length(platform - w.position) < 0.3f;
        if (w.kind == Waypoint::Kind::Ride) {
            target = platform;
            if (docked) ++next_;
            velocity -= horizontal(platformVelocity);
        } else {
            // Set off only with enough time left to get on.
            if (!boarding_ && docked && rest > 1.5f) boarding_ = true;
            if (!boarding_) target = position;
        }
    }

    Vec3 offset = horizontal(target - position);
    float distance = length(offset);
    if (w.kind != Waypoint::Kind::Ride && length(horizontal(w.position - position)) < 0.6f) {
        if (w.kind != Waypoint::Kind::Jump) { boarding_ = false; ++next_; }
        else if (world.grounded) { input.jump = true; ++next_; }
    }
    // Keep the speed up into a jump, slow down for everything else.
    float speed = w.kind == Waypoint::Kind::Jump ? 7.0f : std::min(7.0f, distance * 3);
    Vec3 wish = (normalize(offset) * speed - velocity) * 0.5f;
    input.move = length(wish) > 1 ? normalize(wish) : wish;
    return input;
}
