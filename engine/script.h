#pragma once
#include "level.h"
#include "prefab.h"
#include <functional>
#include <memory>
#include <string>

namespace kiln {

/// What scripts can reach outside of the level. Anything left empty does
/// nothing, so scripts also run in tests without a window.
struct ScriptServices {
    PrefabSource prefab;  // for spawn("prefab", ...)
    std::function<std::string(const std::string&)> load;  // name -> source, throws if missing
    std::function<void(const std::string&, bool error)> log;
    std::function<bool(const std::string& key)> held, pressed;
    std::function<Vec3()> mouse;  // x and y moved this frame
    std::function<void(Vec3 eye, Vec3 target)> camera;
    std::function<void(float x, float y, float size, const std::string&, Vec3 color)> text;
    std::function<void(const std::string& name, float volume, float pitch)> sound;
    std::function<void(const std::string& scene)> goTo;  // empty name: restart
    AssetSource* assets = nullptr;  // required
};

/// Runs the lua scripts of a level: one private environment for every entity
/// with a `script` key. See docs/scripting.md for what scripts can do.
class ScriptHost {
public:
    /// Loads the scripts. `level` has to outlive the host.
    ScriptHost(Level& level, ScriptServices services);
    ~ScriptHost();

    void update(float dt);   // once per fixed step, before physics
    void contacts();         // after physics: calls touch for new contacts
    void draw();             // once per frame, the only time text() works

    /// Scripts that were stopped because of an error.
    int failures() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace kiln
