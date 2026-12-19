#include "stage.h"

namespace kiln {

void Stage::playSound(const std::string& name, float volume, float pitch) {
    if (missingSounds_.contains(name)) return;
    try {
        audio.play(assets.sound(name), volume, pitch);
    } catch (const std::exception& e) {
        missingSounds_.insert(name);
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", e.what());
    }
}

void Stage::switchScene() {
    if (!next_) return;
    scene_ = std::move(next_);
    scene_->enter(*this);
    accumulator_ = 0;
}

void Stage::advance(float dt) {
    switchScene();
    if (scene_) {
        scene_->update(*this, dt);
        for (accumulator_ += dt; accumulator_ >= kFixedStep; accumulator_ -= kFixedStep)
            scene_->fixedUpdate(*this, kFixedStep);
    }
    input.beginFrame();  // "pressed" is over
}

void Stage::singleStep() {
    switchScene();
    if (scene_) scene_->fixedUpdate(*this, kFixedStep);
    accumulator_ = 0;
}

void Stage::render(int width, int height, bool toViewport) {
    width_ = width;
    height_ = height;
    if (!scene_) return;
    float alpha = accumulator_ / kFixedStep;
    renderer.beginFrame(width, height, scene_->camera(alpha), toViewport);
    scene_->render(*this, alpha);
    renderer.endFrame();
}

void renderEntities(Renderer& renderer, Registry& registry, float alpha) {
    registry.each<Transform, MeshRenderer>([&](Entity, Transform& t, MeshRenderer& m) {
        renderer.draw(m.mesh, compose(lerp(t.prevPosition, t.position, alpha),
                                      nlerp(t.prevRotation, t.rotation, alpha), t.scale), m.material);
    });
    registry.each<Transform, PointLight>([&](Entity, Transform& t, PointLight& l) {
        renderer.light(lerp(t.prevPosition, t.position, alpha), l);
    });
}

}  // namespace kiln
