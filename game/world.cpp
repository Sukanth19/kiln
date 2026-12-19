#include "world.h"
#include <stdexcept>

using namespace kiln;

namespace {
constexpr float kRadius = 0.5f;
constexpr float kMaxSpeed = 8.0f;
constexpr float kAcceleration = 24.0f;
constexpr float kAirControl = 0.4f;
constexpr float kJumpSpeed = 8.0f;
constexpr float kForgiveness = 0.1f;  // late or early jump presses still count
}  // namespace

World::World(const std::vector<EntityDesc>& level, const MeshLookup& mesh) {
    for (const EntityDesc& d : level) {
        lowest_ = std::min(lowest_, d.position.y);
        spawn(d, mesh);
    }
    if (!registry.alive(player)) throw std::runtime_error("level has no player");
    if (!registry.alive(goal)) throw std::runtime_error("level has no goal");
}

void World::spawn(const EntityDesc& d, const MeshLookup& mesh) {
    if (d.kind == "waypoint") {
        waypoints.push_back({d.position, d.has("jump")    ? Waypoint::Kind::Jump
                                         : d.has("board") ? Waypoint::Kind::Board
                                         : d.has("ride")  ? Waypoint::Kind::Ride
                                                          : Waypoint::Kind::Roll});
        return;
    }
    Entity e = registry.create();
    auto add = [&](const char* name, Vec3 size, Collider collider, Material material) {
        registry.add(e, Transform::at(d.position, size));
        registry.add(e, collider);
        registry.add(e, MeshRenderer{mesh(name), material});
    };
    auto addMover = [&] {
        if (!d.has("to")) return;
        registry.add(e, Mover{d.position, d.vec3("to", {}), d.number("speed", 3), d.number("pause", 1.5f), 0});
        RigidBody body;
        body.inverseMass = 0;
        registry.add(e, body);
    };

    if (d.kind == "player") {
        player = e;
        spawnPoint_ = d.position;
        add("sphere", {1, 1, 1}, Collider::sphere(kRadius), {{0.95f, 0.38f, 0.12f}, 0.25f, 0, -1});
        RigidBody body;
        body.friction = 1.2f;
        body.restitution = 0.2f;
        registry.add(e, body);
        registry.add(e, Player{});
    } else if (d.kind == "platform") {
        Vec3 size = d.vec3("size", {4, 1, 4});
        add("cube", size, Collider::box(size), {d.vec3("color", {0.50f, 0.56f, 0.66f}), 0.8f, 0, 0.18f});
        addMover();
    } else if (d.kind == "crate") {
        Vec3 size = d.vec3("size", {1, 1, 1});
        add("cube", size, Collider::box(size), {{0.72f, 0.48f, 0.24f}, 0.9f, 0, 0});
        RigidBody body;
        body.inverseMass = 1 / d.number("mass", 0.6f);
        registry.add(e, body);
        registry.add(e, Crate{d.position});
    } else if (d.kind == "gem") {
        add("gem", {0.8f, 1, 0.8f}, Collider::sphere(0.6f, true), {{0.15f, 0.85f, 0.75f}, 0.1f, 0.5f, 0});
        registry.add(e, PointLight{{0.15f, 0.9f, 0.8f}, 4});
        registry.add(e, Gem{});
        ++gemsTotal, ++gemsLeft;
    } else if (d.kind == "hazard") {
        Vec3 size = d.vec3("size", {1, 1, 1});
        add("cube", size, Collider::box(size, true), {{0.9f, 0.10f, 0.12f}, 0.5f, 0.6f, 0});
        registry.add(e, PointLight{{1.0f, 0.15f, 0.1f}, 4});
        registry.add(e, Hazard{});
        addMover();
    } else if (d.kind == "goal") {
        goal = e;
        add("cube", {1.6f, 0.1f, 1.6f}, Collider::box({1.6f, 2, 1.6f}, true), {});
        registry.add(e, PointLight{});
        registry.add(e, Goal{});
    } else {
        throw std::runtime_error("line " + std::to_string(d.line) + ": unknown kind '" + d.kind + "'");
    }
}

void World::respawn() {
    ++falls;
    registry.get<Transform>(player).teleport(spawnPoint_);
    RigidBody& body = registry.get<RigidBody>(player);
    body.velocity = body.angularVelocity = {};
    sinceJumpPress_ = sinceGround_ = 1;
    // Crates may be needed to finish, so they come back too.
    registry.each<Transform, RigidBody, Crate>([](Entity, Transform& t, RigidBody& b, Crate& c) {
        t.teleport(c.spawn);
        b.velocity = {};
    });
}

void World::moveMovers(float dt) {
    registry.each<Transform, RigidBody, Mover>([&](Entity, Transform& t, RigidBody& b, Mover& m) {
        b.velocity = {};
        if (m.rest > 0) {
            m.rest -= dt;
            return;
        }
        Vec3 d = m.to - t.position;
        float distance = length(d);
        if (distance < 1e-3f) {
            std::swap(m.from, m.to);
            m.rest = m.pause;
        } else {
            b.velocity = d * (std::min(m.speed, distance / dt) / distance);
        }
    });
}

void World::movePlayer(const PlayerInput& input, float dt) {
    RigidBody& body = registry.get<RigidBody>(player);
    Vec3 wish = horizontal(input.move);
    float strength = std::min(length(wish), 1.0f);
    wish = normalize(wish);

    sinceGround_ = grounded ? 0 : sinceGround_ + dt;
    sinceJumpPress_ = input.jump ? 0 : sinceJumpPress_ + dt;
    if (sinceGround_ < kForgiveness && sinceJumpPress_ < kForgiveness) {
        body.velocity.y = std::max(body.velocity.y, 0.0f) + kJumpSpeed;
        sinceGround_ = sinceJumpPress_ = 1;
    }
    // Only push while below top speed in that direction: steering and braking
    // stay available and speed from elsewhere is never taken away.
    if (dot(body.velocity, wish) < kMaxSpeed)
        body.velocity += wish * (kAcceleration * strength * (grounded ? 1 : kAirControl) * dt);
    // The spin slows down, and friction passes that on to the ball.
    body.angularVelocity *= std::exp(-(strength > 0 ? 0.5f : 5.0f) * dt);
}

void World::handleContacts() {
    grounded = false;
    bool dead = registry.get<Transform>(player).position.y < lowest_ - 10;
    for (const Contact& c : physics.contacts()) {
        if (c.a != player && c.b != player) continue;
        Entity other = c.a == player ? c.b : c.a;
        Vec3 away = c.a == player ? -c.normal : c.normal;  // from the other thing to the player
        if (!c.trigger) {
            if (away.y > 0.6f) grounded = true;
        } else if (registry.has<Gem>(other)) {
            registry.destroy(other);
            --gemsLeft;
        } else if (registry.has<Hazard>(other)) {
            dead = true;
        } else if (registry.has<Goal>(other) && gemsLeft == 0) {
            won = true;
        }
    }
    if (dead && !won) respawn();
}

void World::step(const PlayerInput& input, float dt) {
    registry.each<Transform>([](Entity, Transform& t) {
        t.prevPosition = t.position;
        t.prevRotation = t.rotation;
    });
    if (!won) time += dt;
    moveMovers(dt);
    movePlayer(won ? PlayerInput{} : input, dt);
    physics.step(registry, dt);
    handleContacts();

    registry.each<Transform, Gem>([&](Entity, Transform& t, Gem&) {
        t.rotation = normalize(Quat::axisAngle({0, 1, 0}, 2 * dt) * t.rotation);
    });
    // The goal lights up once every gem is collected.
    bool open = gemsLeft == 0;
    Vec3 color = open ? Vec3{1.0f, 0.80f, 0.20f} : Vec3{0.25f, 0.25f, 0.30f};
    registry.get<MeshRenderer>(goal).material = {color, 0.4f, open ? 1.0f : 0.0f, 0};
    registry.get<PointLight>(goal) = {open ? color : Vec3{}, 8};
}
