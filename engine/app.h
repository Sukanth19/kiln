#pragma once
#include "audio.h"
#include "renderer.h"
#include <SDL3/SDL.h>
#include <memory>
#include <string>

namespace kiln {

class App;

/// What runs in the window: the editor, or a game on its own.
class Client {
public:
    virtual ~Client() = default;
    virtual void event(App&, const SDL_Event&) {}
    /// Updates and draws one frame.
    virtual void frame(App&, float dt) = 0;
    /// The window wants to close. Return false to stay open, for example to
    /// ask about unsaved work first.
    virtual bool mayClose(App&) { return true; }
    /// A browser took the captured mouse back, which it does on escape.
    virtual void mouseLost(App&) {}
};

struct AppConfig {
    std::string title = "kiln";
    std::string shaderDir;
    int width = 1280, height = 720;
    // Render this many frames at a fixed 60 fps with no window, save the last
    // one as a bmp, and quit.
    int captureFrames = 0;
    std::string capturePath;
};

/// The window, the opengl context and the main loop.
class App {
public:
    explicit App(AppConfig config);
    ~App();
    App(const App&) = delete;
    App& operator=(const App&) = delete;

    /// In a browser this returns at once and the page keeps calling frames, so
    /// the app and the client have to stay alive after it.
    void run(Client& client);
    void quit() { running_ = false; }
    void captureMouse(bool on);

    Renderer& renderer() { return *renderer_; }
    Audio& audio() { return *audio_; }
    SDL_Window* window() { return window_; }
    SDL_GLContext context() { return gl_; }
    bool capturing() const { return config_.captureFrames > 0; }
    int width() const { return width_; }
    int height() const { return height_; }
    float fps() const { return fps_; }

private:
    void step(Client& client);
    void saveFrame();

    AppConfig config_;
    SDL_Window* window_ = nullptr;
    SDL_GLContext gl_ = nullptr;
    std::unique_ptr<Renderer> renderer_;
    std::unique_ptr<Audio> audio_;
    Client* client_ = nullptr;
    Uint64 last_ = 0;
    int frame_ = 0;
    float sinceReload_ = 0;
    bool running_ = true, mouseCaptured_ = false, mouseLocked_ = false;
    int width_ = 0, height_ = 0;
    float fps_ = 0;
};

}  // namespace kiln
