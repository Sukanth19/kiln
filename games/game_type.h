#pragma once
#include "stage.h"
#include <memory>
#include <string>
#include <vector>

/// A kind of game that projects can pick. The editor only knows this interface,
/// so a new game shows up in it by being added to gameTypes().
class GameType {
public:
    virtual ~GameType() = default;
    virtual std::string id() const = 0;
    virtual std::string description() const = 0;
    /// Entity kinds that come on top of the basic ones.
    virtual std::vector<kiln::Kind> kinds() const { return {}; }
    /// Whether entities with a `script` key do anything.
    virtual bool runsScripts() const { return false; }
    /// A level to look at, not running.
    virtual std::unique_ptr<kiln::Level> load(const std::vector<kiln::EntityDesc>& scene,
                                              const kiln::MeshLookup& mesh) const = 0;
    /// Puts the first scene on the stage and binds the controls.
    virtual void start(kiln::Stage& stage, const std::string& scene, bool bot) const = 0;
    /// The way in when the game runs on its own.
    virtual void startTitle(kiln::Stage& stage, const std::string& scene) const { start(stage, scene, false); }
    /// Text of the first scene of a new project.
    virtual std::string starterScene() const = 0;
    /// Scripts for a new project, as pairs of name and source.
    virtual std::vector<std::pair<std::string, std::string>> starterScripts() const { return {}; }
};

const std::vector<std::unique_ptr<GameType>>& gameTypes();
/// Null if there is none with this id.
const GameType* findGameType(const std::string& id);
