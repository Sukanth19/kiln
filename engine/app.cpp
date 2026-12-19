#include "app.h"
#include <stdexcept>

namespace kiln {
namespace {
[[noreturn]] void sdlFail(const std::string& what) { throw std::runtime_error(what + ": " + SDL_GetError()); }
}  // namespace

App::App(AppConfig config) : config_(std::move(config)) {
    if (config_.captureFrames > 0) SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
    if (!SDL_Init(SDL_INIT_VIDEO)) sdlFail("cannot start sdl");
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 1);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 4);
    const SDL_WindowFlags flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    window_ = SDL_CreateWindow(config_.title.c_str(), config_.width, config_.height, flags);
    if (!window_) {  // some drivers have no multisampling
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 0);
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 0);
        window_ = SDL_CreateWindow(config_.title.c_str(), config_.width, config_.height, flags);
    }
    if (!window_) sdlFail("cannot open a window");
    gl_ = SDL_GL_CreateContext(window_);
    if (!gl_) sdlFail("cannot create an opengl 3.3 context");
    SDL_GL_SetSwapInterval(config_.captureFrames > 0 ? 0 : 1);
    renderer_ = std::make_unique<Renderer>(config_.shaderDir);
    audio_ = std::make_unique<Audio>(!capturing());
    SDL_GetWindowSizeInPixels(window_, &width_, &height_);
}

App::~App() {
    audio_.reset();
    renderer_.reset();  // needs the context alive
    if (gl_) SDL_GL_DestroyContext(gl_);
    if (window_) SDL_DestroyWindow(window_);
    SDL_Quit();
}

void App::captureMouse(bool on) {
    if (on == mouseCaptured_ || capturing()) return;
    mouseCaptured_ = on;
    SDL_SetWindowRelativeMouseMode(window_, on);
}

void App::run(Client& client) {
    Uint64 last = SDL_GetTicksNS();
    float sinceReload = 0;

    for (int frame = 1; running_; ++frame) {
        Uint64 now = SDL_GetTicksNS();
        float real = float(double(now - last) * 1e-9);
        last = now;
        if (frame > 2 && real > 0) fps_ = fps_ == 0 ? 1 / real : fps_ + (1 / real - fps_) * 0.05f;
        // After a stall, slow down instead of simulating a huge backlog.
        float dt = capturing() ? 1.0f / 60.0f : std::min(real, 0.1f);

        for (SDL_Event e; SDL_PollEvent(&e);) {
            if (e.type == SDL_EVENT_QUIT && client.mayClose(*this)) running_ = false;
            client.event(*this, e);
        }
        if ((sinceReload += dt) > 0.5f) {
            sinceReload = 0;
            renderer_->reloadChangedShaders();
        }
        SDL_GetWindowSizeInPixels(window_, &width_, &height_);
        client.frame(*this, dt);
        if (capturing() && frame == config_.captureFrames) {
            saveFrame();
            running_ = false;
        }
        SDL_GL_SwapWindow(window_);
    }
}

void App::saveFrame() {
    std::vector<unsigned char> pixels = renderer_->readPixels(width_, height_);
    SDL_Surface* s = SDL_CreateSurfaceFrom(width_, height_, SDL_PIXELFORMAT_RGB24, pixels.data(), width_ * 3);
    if (!s) sdlFail("cannot create the capture");
    bool ok = SDL_FlipSurface(s, SDL_FLIP_VERTICAL) && SDL_SaveBMP(s, config_.capturePath.c_str());
    SDL_DestroySurface(s);
    if (!ok) sdlFail("cannot save " + config_.capturePath);
}

}  // namespace kiln
