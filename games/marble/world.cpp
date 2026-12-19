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

Burst sparks(Vec3 color, int count, float speed = 4) {
    Burst b;
    b.count = count;
    b.color = color;
    b.speed = speed;
    b.size = 0.11f;
    b.life = 0.9f;
    b.glow = true;
    return b;
}
}  // namespace

const std::vector<Kind>& World::kinds() {
    using T = Field::Type;
    static const std::vector<Kind> kinds = [] {
        const Field size{"size", T::Vec3, "1,1,1", "width, height, depth"};
        std::vector<Field> platform{{"size", T::Vec3, "4,1,4", "width, height, depth"},
                                    rotationField(), {"color", T::Color, "0.5,0.56,0.66", ""}};
        std::vector<Field> hazard{size, rotationField()};
        for (const Field& f : moverFields()) platform.push_back(f), hazard.push_back(f);
        return std::vector<Kind>{
            {"player", "the marble, one per level", {}},
            {"goal", "opens once every gem is collected, one per level", {}},
            {"gem", "collect all of them", {}},
            {"platform", "something to roll on", platform},
            {"crate", "can be pushed around, returns after a fall",
             {size, rotationField(), {"mass", T::Number, "0.6", "", 0.05f}}},
            {"hazard", "touching it sends you back to the start", hazard},
            {"waypoint", "a step for the bot that tests the level",
             {{"jump", T::Flag, "", "jump here"},
              {"board", T::Flag, "", "wait for the moving platform, then get on"},
              {"ride", T::Flag, "", "stay on the moving platform until it gets here"}}},
        };
    }();
    return kinds;
}

World::World(const std::vector<EntityDesc>& scene, AssetSource& assets) {
    for (const EntityDesc& d : scene) lowest_ = std::min(lowest_, d.position.y);
    populate(scene, assets);
}

void World::requirePlayable() {
    if (!registry.alive(player)) throw std::runtime_error("this level has no player, add one to play it");
    if (!registry.alive(goal)) throw std::runtime_error("this level has no goal, add one to play it");
}

bool World::spawn(Entity e, const EntityDesc& d, AssetSource& assets) {
    if (d.kind == "waypoint") {
        waypoints.push_back({d.position, d.has("jump")    ? Waypoint::Kind::Jump
                                         : d.has("board") ? Waypoint::Kind::Board
                                         : d.has("ride")  ? Waypoint::Kind::Ride
                                                          : Waypoint::Kind::Roll});
        return true;
    }
    auto add = [&](const char* name, Vec3 size, Collider collider, Material material) {
        registry.add(e, Transform::at(d.position, size));
        registry.add(e, collider);
        registry.add(e, MeshRenderer{assets.mesh(name), material});
    };

    if (d.kind == "player") {
        if (registry.alive(player)) throw std::runtime_error("line " + std::to_string(d.line) + ": only one player fits");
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
        addMover(e, d);
    } else if (d.kind == "crate") {
        Vec3 size = d.vec3("size", {1, 1, 1});
        add("cube", size, Collider::box(size), {{0.72f, 0.48f, 0.24f}, 0.9f, 0, 0});
        RigidBody body;
        body.inverseMass = 1 / d.number("mass", 0.6f);
        registry.add(e, body);
        registry.add(e, Crate{d.position, fromDegrees(d.vec3("rotation", {}))});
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
        addMover(e, d);
    } else if (d.kind == "goal") {
        if (registry.alive(goal)) throw std::runtime_error("line " + std::to_string(d.line) + ": only one goal fits");
        goal = e;
        add("cube", {1.6f, 0.1f, 1.6f}, Collider::box({1.6f, 2, 1.6f}, true), {{0.25f, 0.25f, 0.30f}, 0.4f, 0, 0});
        registry.add(e, PointLight{{}, 8});
        registry.add(e, Goal{});
    } else {
        return Level::spawn(e, d, assets);
    }
    return true;
}

void World::respawn() {
    ++falls;
    noises.push_back({"lose"});
    particles.emit(spawnPoint_, sparks({1, 0.45f, 0.15f}, 20));
    registry.get<Transform>(player).teleport(spawnPoint_);
    RigidBody& body = registry.get<RigidBody>(player);
    body.velocity = body.angularVelocity = {};
    sinceJumpPress_ = sinceGround_ = 1;
    // Crates may be needed to finish, so they come back too.
    registry.each<Transform, RigidBody, Crate>([](Entity, Transform& t, RigidBody& b, Crate& c) {
        t.teleport(c.spawn);
        t.rotation = t.prevRotation = c.rotation;
        b.velocity = b.angularVelocity = {};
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
        noises.push_back({"jump", 0.6f});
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
            if (c.speed > 2) noises.push_back({"hit", std::min(c.speed / 12, 1.0f)});
        } else if (registry.has<Gem>(other)) {
            particles.emit(registry.get<Transform>(other).position, sparks({0.15f, 0.9f, 0.8f}, 24));
            registry.destroy(other);
            --gemsLeft;
            noises.push_back({"coin", 0.7f});
        } else if (registry.has<Hazard>(other)) {
            dead = true;
        } else if (registry.has<Goal>(other) && gemsLeft == 0) {
            if (!won) {
                noises.push_back({"win"});
                particles.emit(registry.get<Transform>(goal).position, sparks({1, 0.75f, 0.2f}, 120, 9));
            }
            won = true;
        }
    }
    if (dead && !won) respawn();
}

void World::step(const PlayerInput& input, float dt) {
    rememberTransforms();
    noises.clear();
    if (!won) time += dt;
    moveMovers(dt);
    movePlayer(won ? PlayerInput{} : input, dt);
    physics.step(registry, dt);
    raiseDust();
    handleContacts();
    moveParticles(dt);

    registry.each<Transform, Gem>([&](Entity, Transform& t, Gem&) {
        t.rotation = normalize(Quat::axisAngle({0, 1, 0}, 2 * dt) * t.rotation);
    });
    // The goal lights up once every gem is collected.
    bool open = gemsLeft == 0;
    Vec3 color = open ? Vec3{1.0f, 0.80f, 0.20f} : Vec3{0.25f, 0.25f, 0.30f};
    registry.get<MeshRenderer>(goal).material = {color, 0.4f, open ? 1.0f : 0.0f, 0};
    registry.get<PointLight>(goal) = {open ? color : Vec3{}, 8};
}
