#pragma once
#include "assets.h"
#include "ecs.h"
#include "input.h"
#include "renderer.h"
#include <memory>
#include <string>

namespace kiln {

class App;

/// One screen of a game: a menu, a level.
class Scene {
public:
    virtual ~Scene() = default;
    virtual void enter(App&) {}
    virtual void update(App&, float /*dt*/) {}       // once per frame: input, camera
    virtual void fixedUpdate(App&, float /*dt*/) {}  // at a constant rate: simulation
    /// alpha is how far we are between the last two fixed updates, 0 to 1.
    virtual void render(App&, float alpha) = 0;
    virtual Camera camera(float alpha) const = 0;
};

struct AppConfig {
    std::string title = "kiln";
    std::string assetRoot;
    int width = 1280, height = 720;
    // Render this many frames at a fixed 60 fps with no window, save the last
    // one as a bmp, and quit.
    int captureFrames = 0;
    std::string capturePath;
};

class App {
public:
    static constexpr float kFixedStep = 1.0f / 120.0f;

    explicit App(AppConfig config);
    ~App();
    App(const App&) = delete;
    App& operator=(const App&) = delete;

    void run(std::unique_ptr<Scene> first);
    /// Takes effect at the start of the next frame, so it is safe from a scene.
    void setScene(std::unique_ptr<Scene> next) { next_ = std::move(next); }
    void quit() { running_ = false; }
    void captureMouse(bool on);

    Input input;
    Renderer& renderer() { return *renderer_; }
    Assets& assets() { return *assets_; }
    int width() const { return width_; }
    int height() const { return height_; }
    float fps() const { return fps_; }

private:
    void saveFrame();

    AppConfig config_;
    SDL_Window* window_ = nullptr;
    SDL_GLContext gl_ = nullptr;
    std::unique_ptr<Renderer> renderer_;
    std::unique_ptr<Assets> assets_;
    std::unique_ptr<Scene> scene_, next_;
    bool running_ = true;
    int width_ = 0, height_ = 0;
    float fps_ = 0;
};

/// Draws every entity with a transform and a mesh, and adds the point lights.
void renderEntities(Renderer& renderer, Registry& registry, float alpha);

}  // namespace kiln
