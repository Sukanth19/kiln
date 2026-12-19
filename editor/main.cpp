#include "editor.h"
#include <SDL3/SDL_main.h>
#include <cstdio>
#include <cstring>
#include <exception>

namespace {
void usage() {
    std::puts("kiln [PROJECT] [options]\n"
              "\n"
              "Without a project it opens the project list. PROJECT is a name from the\n"
              "projects folder, or a path.\n"
              "\n"
              "  --play             run the project instead of editing it\n"
              "  --scene NAME       with --play: start at this scene\n"
              "  --bot              with --scene: let the bot play\n"
              "  --projects DIR     use another projects folder\n"
              "  --capture N FILE   render N frames without a window, save the last as a bmp");
}
}  // namespace

int main(int argc, char** argv) {
    kiln::AppConfig config;
    config.shaderDir = KILN_SHADER_DIR;
    config.width = 1440;
    config.height = 860;
    std::string projects = KILN_PROJECTS_DIR, name, scene;
    bool play = false, bot = false;
    for (int i = 1; i < argc; ++i) {
        auto is = [&](const char* option, int values) { return !std::strcmp(argv[i], option) && i + values < argc; };
        if (is("--play", 0)) play = true;
        else if (is("--bot", 0)) bot = true;
        else if (is("--scene", 1)) scene = argv[++i];
        else if (is("--projects", 1)) projects = argv[++i];
        else if (is("--capture", 2)) {
            config.captureFrames = std::atoi(argv[++i]);
            config.capturePath = argv[++i];
            if (config.captureFrames < 1) return usage(), 2;
        } else if (argv[i][0] != '-' && name.empty()) name = argv[i];
        else return usage(), 2;
    }
    if ((play && name.empty()) || (!scene.empty() && !play) || (bot && scene.empty())) return usage(), 2;

    try {
        kiln::Project project;
        if (!name.empty())
            project = kiln::Project::load(name.find('/') == std::string::npos ? projects + "/" + name : name);
        if (play) config.title = project.name;
#ifdef __EMSCRIPTEN__
        // The browser calls the frames after main is over, so these stay alive.
        auto* web = new kiln::App(config);
        auto* shown = new Editor(*web, projects, name.empty() || play ? nullptr : &project);
        if (play) shown->run(project);
        web->run(*shown);
        return 0;
#endif
        kiln::App app(config);
        if (play) {
            Player player(app, project, scene, bot);
            struct Standalone : kiln::Client {
                Player& inner;
                explicit Standalone(Player& p) : inner(p) {}
                void event(kiln::App& a, const SDL_Event& e) override { inner.event(a, e); }
                void frame(kiln::App& a, float dt) override {
                    inner.frame(a, dt);
                    if (inner.finished()) a.quit();
                }
            } client(player);
            app.run(client);
        } else {
            Editor editor(app, projects, name.empty() ? nullptr : &project);
            app.run(editor);
        }
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }
}
