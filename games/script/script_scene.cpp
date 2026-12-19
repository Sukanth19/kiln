#include "script_scene.h"

using namespace kiln;

void ScriptScene::enter(Stage& stage) {
    std::vector<EntityDesc> scene = stage.loadScene(name_);
    now_ = {{8, 6, 12}, {}};
    for (const EntityDesc& d : scene)
        if (d.kind == "camera") {
            now_.position = d.position;
            now_.target = d.vec3("look", {});
            break;
        }
    before_ = now_;

    ScriptServices s;
    s.assets = &stage.assets;
    level_.populate(scene, stage.assets);
    s.load = stage.loadScript;
    s.prefab = stage.loadPrefab;
    s.log = [](const std::string& text, bool error) {
        if (error) SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", text.c_str());
        else SDL_Log("%s", text.c_str());
    };
    s.held = [&stage](const std::string& key) { return stage.input.keyHeld(key); };
    s.pressed = [this](const std::string& key) {
        return std::find(pressed_.begin(), pressed_.end(), Input::keyName(key)) != pressed_.end();
    };
    s.mouse = [this] { return mouse_; };
    s.camera = [this](Vec3 eye, Vec3 target) {
        now_.position = eye;
        now_.target = target;
        if (!aimed_) before_ = now_;  // no sweep in from the old place
        aimed_ = true;
    };
    s.text = [&stage](float x, float y, float size, const std::string& text, Vec3 color) {
        float px = std::max(1.0f, std::floor(float(stage.height()) / 240 * size));
        float left = x * float(stage.width()) - Renderer::textWidth(text, px) * x;  // 0 left, 0.5 centred, 1 right
        float top = y * (float(stage.height()) - 8 * px);
        stage.renderer.text(left + px * 0.6f, top + px * 0.6f, px, text, {0.05f, 0.06f, 0.12f});
        stage.renderer.text(left, top, px, text, color);
    };
    s.sound = [&stage](const std::string& name, float volume, float pitch) { stage.playSound(name, volume, pitch); };
    s.goTo = [this, &stage](const std::string& scene_) {
        const std::string next = scene_.empty() ? name_ : scene_;
        stage.setScene(std::make_unique<ScriptScene>(next));
    };
    scripts_ = std::make_unique<ScriptHost>(level_, std::move(s));
    stage.captureMouse(true);
}

void ScriptScene::update(Stage& stage, float) {
    if (stage.input.pressed("back")) return stage.quit();
    // Steps can be rarer than frames: collect what happened in between.
    for (const std::string& key : stage.input.keysPressed()) pressed_.push_back(key);
    mouse_ += {stage.input.mouseDx(), stage.input.mouseDy(), 0};
}

void ScriptScene::fixedUpdate(Stage&, float dt) {
    before_ = now_;
    level_.rememberTransforms();
    scripts_->update(dt);
    level_.moveMovers(dt);
    level_.physics.step(level_.registry, dt);
    scripts_->contacts();
    level_.moveParticles(dt);
    pressed_.clear();
    mouse_ = {};
}

Camera ScriptScene::camera(float alpha) const {
    return {lerp(before_.position, now_.position, alpha), lerp(before_.target, now_.target, alpha)};
}

void ScriptScene::render(Stage& stage, float alpha) {
    renderLevel(stage.renderer, level_, alpha);
    scripts_->draw();
}
