#pragma once
#include "components.h"
#include "ecs.h"
#include "physics.h"
#include "scene_file.h"
#include <functional>
#include <string>
#include <vector>

// Components only this game cares about.
struct Player {};
struct Gem {};
struct Goal {};
struct Hazard {};
struct Crate {
    kiln::Vec3 spawn;
};
/// Moves back and forth between two points, resting at each end.
struct Mover {
    kiln::Vec3 from, to;
    float speed = 3, pause = 1.5f, rest = 0;
};

/// A step for the bot. See assets/levels/README.md.
struct Waypoint {
    kiln::Vec3 position;
    enum class Kind { Roll, Jump, Board, Ride } kind = Kind::Roll;
};

struct PlayerInput {
    kiln::Vec3 move;  // horizontal, length up to 1
    bool jump = false;
};

/// One running level: entities, physics and rules. Knows nothing about windows
/// or rendering, so the tests can run it too.
class World {
public:
    using MeshLookup = std::function<kiln::MeshHandle(const std::string&)>;

    World(const std::vector<kiln::EntityDesc>& level, const MeshLookup& mesh);
    void step(const PlayerInput& input, float dt);

    kiln::Registry registry;
    kiln::Physics physics;
    kiln::Entity player, goal;
    std::vector<Waypoint> waypoints;
    int gemsLeft = 0, gemsTotal = 0, falls = 0;
    float time = 0;
    bool won = false;
    bool grounded = false;

private:
    void spawn(const kiln::EntityDesc& d, const MeshLookup& mesh);
    void respawn();
    void moveMovers(float dt);
    void movePlayer(const PlayerInput& input, float dt);
    void handleContacts();

    kiln::Vec3 spawnPoint_;
    float lowest_ = 0;
    float sinceGround_ = 1, sinceJumpPress_ = 1;
};
