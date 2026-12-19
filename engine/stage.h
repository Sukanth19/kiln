#pragma once
#include "assets.h"
#include "input.h"
#include "level.h"
#include "prefab.h"
#include "renderer.h"
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace kiln {

class Stage;

/// One screen of a game: a menu, a level.
class Scene {
public:
    virtual ~Scene() = default;
    virtual void enter(Stage&) {}
    virtual void update(Stage&, float /*dt*/) {}       // once per frame: input, camera
    virtual void fixedUpdate(Stage&, float /*dt*/) {}  // at a constant rate: simulation
    /// alpha is how far we are between the last two fixed updates, 0 to 1.
    virtual void render(Stage&, float alpha) = 0;
    virtual Camera camera(float alpha) const = 0;
};

/// Runs a game. The player gives it a whole window, the editor a viewport.
class Stage {
public:
    static constexpr float kFixedStep = 1.0f / 120.0f;

    Stage(Renderer& r, Assets& a, Audio& s) : renderer(r), assets(a), audio(s) {}
    ~Stage() { audio.stopAll(); }

    Input input;
    Renderer& renderer;
    Assets& assets;
    Audio& audio;
    /// Where scenes come from, with all prefabs filled in. The editor returns
    /// what is being edited.
    std::function<std::vector<EntityDesc>(const std::string&)> loadScene;
    PrefabSource loadPrefab;  // for scripts that spawn them
    /// Source of a lua script by name.
    std::function<std::string(const std::string&)> loadScript;
    std::vector<std::string> scenes;  // in order
    bool inEditor = false;
    float fps = 0;

    /// Takes effect at the start of the next frame, so it is safe from a scene.
    void setScene(std::unique_ptr<Scene> next) { next_ = std::move(next); }
    void quit() { finished_ = true; }
    /// A missing file is logged once and stays silent after that.
    void playSound(const std::string& name, float volume = 1, float pitch = 1);
    void captureMouse(bool on) { wantsMouse_ = on; }
    bool finished() const { return finished_; }
    bool wantsMouse() const { return wantsMouse_; }
    int width() const { return width_; }
    int height() const { return height_; }

    /// Feed events to `input` first, then call these once per frame.
    void advance(float dt);
    void singleStep();  // while paused
    void render(int width, int height, bool toViewport);

private:
    void switchScene();
    std::set<std::string> missingSounds_;
    std::unique_ptr<Scene> scene_, next_;
    bool finished_ = false, wantsMouse_ = false;
    int width_ = 1, height_ = 1;
    float accumulator_ = 0;
};

/// Draws every entity with a transform and a mesh, the particles, and adds the
/// point lights.
void renderLevel(Renderer& renderer, Level& level, float alpha);

}  // namespace kiln
