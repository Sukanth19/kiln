#include "play_scene.h"
#include <SDL3/SDL_main.h>
#include <cstdio>
#include <cstring>
#include <exception>

namespace {
void usage() {
    std::puts("marble [--level N] [--bot] [--assets DIR] [--capture FRAMES FILE.bmp]\n"
              "  --level    skip the title and start on level N\n"
              "  --bot      let the bot play\n"
              "  --assets   use another asset folder\n"
              "  --capture  render FRAMES frames without a window and save the last one");
}
}  // namespace

int main(int argc, char** argv) {
    kiln::AppConfig config;
    config.title = "marble";
    config.assetRoot = KILN_ASSET_DIR;
    int level = 0;
    bool bot = false;
    for (int i = 1; i < argc; ++i) {
        auto is = [&](const char* name, int values) { return !std::strcmp(argv[i], name) && i + values < argc; };
        if (is("--level", 1)) level = std::atoi(argv[++i]);
        else if (is("--bot", 0)) bot = true;
        else if (is("--assets", 1)) config.assetRoot = argv[++i];
        else if (is("--capture", 2)) {
            config.captureFrames = std::atoi(argv[++i]);
            config.capturePath = argv[++i];
            if (config.captureFrames < 1) return usage(), 2;
        } else return usage(), 2;
    }
    if (level < 0 || level > kLevelCount) return usage(), 2;

    try {
        kiln::App app(config);
        app.input.bind("forward", {SDL_SCANCODE_W});
        app.input.bind("back_up", {SDL_SCANCODE_S});
        app.input.bind("left", {SDL_SCANCODE_A});
        app.input.bind("right", {SDL_SCANCODE_D});
        app.input.bind("jump", {SDL_SCANCODE_SPACE});
        app.input.bind("look_left", {SDL_SCANCODE_LEFT, SDL_SCANCODE_Q});
        app.input.bind("look_right", {SDL_SCANCODE_RIGHT, SDL_SCANCODE_E});
        app.input.bind("look_up", {SDL_SCANCODE_UP});
        app.input.bind("look_down", {SDL_SCANCODE_DOWN});
        app.input.bind("start", {SDL_SCANCODE_RETURN, SDL_SCANCODE_SPACE});
        app.input.bind("restart", {SDL_SCANCODE_R});
        app.input.bind("back", {SDL_SCANCODE_ESCAPE});
        app.input.bind("stats", {SDL_SCANCODE_F3});
        if (level == 0) app.run(std::make_unique<PlayScene>(1, true, true));
        else app.run(std::make_unique<PlayScene>(level, bot, false));
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }
}
