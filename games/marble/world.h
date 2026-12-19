#pragma once
#include "level.h"
#include <string>
#include <vector>

// Components only this game cares about.
struct Player {};
struct Gem {};
struct Goal {};
struct Hazard {};
struct Crate {
    kiln::Vec3 spawn;
    kiln::Quat rotation;
};
/// A step for the bot. See projects/README.md.
struct Waypoint {
    kiln::Vec3 position;
    enum class Kind { Roll, Jump, Board, Ride } kind = Kind::Roll;
};

struct PlayerInput {
    kiln::Vec3 move;  // horizontal, length up to 1
    bool jump = false;
};

/// A level of the marble game. Knows nothing about windows or rendering, so the
/// tests can run it too.
class World : public kiln::Level {
public:
    World(const std::vector<kiln::EntityDesc>& scene, kiln::AssetSource& assets);
    /// Throws std::runtime_error if something needed to play is missing. An
    /// unfinished level can still be shown in the editor.
    void requirePlayable();
    void step(const PlayerInput& input, float dt);

    static const std::vector<kiln::Kind>& kinds();

    kiln::Entity player, goal;
    std::vector<Waypoint> waypoints;
    int gemsLeft = 0, gemsTotal = 0, falls = 0;
    float time = 0;
    /// What could be heard in the last step.
    struct Noise {
        const char* sound;
        float volume = 1;
    };
    std::vector<Noise> noises;
    bool won = false;
    bool grounded = false;

private:
    bool spawn(kiln::Entity e, const kiln::EntityDesc& d, kiln::AssetSource& assets) override;
    void respawn();
    void movePlayer(const PlayerInput& input, float dt);
    void handleContacts();

    kiln::Vec3 spawnPoint_;
    float lowest_ = 0;
    float sinceGround_ = 1, sinceJumpPress_ = 1;
};
