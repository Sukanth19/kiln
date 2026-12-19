#include "player.h"
#include <stdexcept>

using namespace kiln;

Player::Player(App& app, const Project& project, const std::string& scene, bool bot)
    : assets_(project.folder, app.renderer()), stage_(app.renderer(), assets_, app.audio()) {
    const GameType* type = findGameType(project.game);
    if (!type) throw std::runtime_error("project " + project.name + " wants an unknown game: " + project.game);
    stage_.scenes = project.scenes();
    if (stage_.scenes.empty()) throw std::runtime_error("project " + project.name + " has no scenes");
    stage_.loadScene = [project](const std::string& name) { return project.scene(name); };
    stage_.loadPrefab = [project](const std::string& name) { return project.prefab(name); };
    stage_.loadScript = [project](const std::string& name) { return readText(project.scriptPath(name)); };
    if (scene.empty()) type->startTitle(stage_, project.start);
    else type->start(stage_, scene, bot);
}

void Player::event(App&, const SDL_Event& e) { stage_.input.handle(e); }

void Player::frame(App& app, float dt) {
    stage_.fps = app.fps();
    stage_.advance(dt);
    app.captureMouse(stage_.wantsMouse() && !stage_.finished());
    stage_.render(app.width(), app.height(), false);
}
