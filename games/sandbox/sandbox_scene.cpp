#include "sandbox_scene.h"

using namespace kiln;

namespace {
constexpr size_t kMaxThrown = 60;  // the oldest ball goes first
}

void SandboxScene::enter(Stage& stage) {
    std::vector<EntityDesc> scene = stage.loadScene(name_);
    level_.populate(scene, stage.assets);
    Vec3 look;
    for (const EntityDesc& d : scene)
        if (d.kind == "camera") {
            eye_ = d.position;
            look = d.vec3("look", {});
            break;
        }
    Vec3 f = normalize(look - eye_);
    yaw_ = std::atan2(-f.x, -f.z);
    pitch_ = std::asin(std::clamp(f.y, -1.0f, 1.0f));
    stage.captureMouse(true);
}

Vec3 SandboxScene::forward() const {
    return {-std::sin(yaw_) * std::cos(pitch_), std::sin(pitch_), -std::cos(yaw_) * std::cos(pitch_)};
}

void SandboxScene::throwBall(Stage& stage) {
    if (thrown_.size() == kMaxThrown) {
        level_.registry.destroy(thrown_.front());
        thrown_.erase(thrown_.begin());
    }
    Entity e = level_.registry.create();
    level_.registry.add(e, Transform::at(eye_ + forward(), {0.7f, 0.7f, 0.7f}));
    level_.registry.add(e, Collider::sphere(0.35f));
    level_.registry.add(e, MeshRenderer{stage.assets.mesh("sphere"), {{0.95f, 0.38f, 0.12f}, 0.25f, 0, -1}});
    RigidBody body;
    body.velocity = forward() * 18;
    body.inverseMass = 0.25f;  // heavy enough to bring a wall down
    body.restitution = 0.3f;
    level_.registry.add(e, body);
    thrown_.push_back(e);
    stage.playSound("throw", 0.6f);
}

void SandboxScene::update(Stage& stage, float dt) {
    if (stage.input.pressed("back")) return stage.quit();
    if (stage.input.pressed("restart")) return stage.setScene(std::make_unique<SandboxScene>(name_));
    yaw_ -= stage.input.mouseDx() * 0.003f;
    pitch_ = std::clamp(pitch_ - stage.input.mouseDy() * 0.003f, -1.5f, 1.5f);
    Vec3 right{std::cos(yaw_), 0, -std::sin(yaw_)};
    Vec3 move = forward() * stage.input.axis("back_up", "forward") + right * stage.input.axis("left", "right") +
                Vec3{0, stage.input.axis("down", "up"), 0};
    eye_ += normalize(move) * (8 * dt);
    if (stage.input.pressed("throw")) throwBall(stage);
}

void SandboxScene::fixedUpdate(Stage& stage, float dt) {
    level_.rememberTransforms();
    level_.moveMovers(dt);
    level_.physics.step(level_.registry, dt);
    level_.raiseDust();
    level_.moveParticles(dt);
    // Only the hardest hit of each step, or a falling wall would be noise.
    float hardest = 0;
    for (const Contact& c : level_.physics.contacts())
        if (!c.trigger) hardest = std::max(hardest, c.speed);
    if (hardest > 2) stage.playSound("hit", std::min(hardest / 14, 1.0f), 0.9f + 0.02f * std::min(hardest, 15.0f));
}

Camera SandboxScene::camera(float) const { return {eye_, eye_ + forward()}; }

void SandboxScene::render(Stage& stage, float alpha) {
    renderLevel(stage.renderer, level_, alpha);
    float px = std::max(1.0f, std::floor(float(stage.height()) / 300));
    stage.renderer.text(px * 4, float(stage.height()) - px * 12, px,
                        "WASD FLY   Q E DOWN UP   MOUSE LOOK   SPACE THROW   R RESTART", {1, 1, 1});
}
