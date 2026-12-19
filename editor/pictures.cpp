#include "pictures.h"
#include "assets.h"
#include "game_type.h"
#include "stage.h"
#include <SDL3/SDL.h>

using namespace kiln;

void Pictures::clear() {
    for (const auto& [name, id] : made_)
        if (id) renderer_.destroyImage(id);
    made_.clear();
}

unsigned Pictures::ofFile(const std::string& png) {
    if (auto it = made_.find(png); it != made_.end()) return it->second;
    unsigned id = 0;
    try {
        const Picture p = Assets::loadPicture(png);
        id = renderer_.createImage(p.width, p.height, p.pixels.data());
    } catch (const std::exception& e) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", e.what());
    }
    return made_[png] = id;
}

unsigned Pictures::ofProject(const Project& project) {
    if (auto it = made_.find(project.folder); it != made_.end()) return it->second;
    if (drewOne_) return 0;
    drewOne_ = true;
    unsigned id = 0;
    try {
        id = drawProject(project);
    } catch (const std::exception&) {
        // Opening the project says what is wrong. The list only has no picture.
    }
    return made_[project.folder] = id;
}

unsigned Pictures::drawProject(const Project& project) {
    const GameType* type = findGameType(project.game);
    if (!type) return 0;
    const std::vector<EntityDesc> scene = loadScene(project.scenePath(project.start));
    Assets assets(project.folder, renderer_);
    const std::unique_ptr<Level> level = type->load(scene, assets);
    for (int i = 0; i < 90; ++i) level->moveParticles(1.0f / 60);  // a fire should burn

    // From its camera, or else from behind the first thing in it.
    Camera camera;
    if (!scene.empty()) camera = {scene[0].position + Vec3{3, 5, 9}, scene[0].position + Vec3{0, 0, -3}};
    for (const EntityDesc& d : scene)
        if (d.kind == "camera") {
            camera = {d.position, d.vec3("look", {})};
            break;
        }
    renderer_.beginFrame(kWidth, kHeight, camera, true);
    renderLevel(renderer_, *level, 1);
    renderer_.endFrame();
    return renderer_.createImage(kWidth, kHeight, renderer_.viewportPixels().data());
}
