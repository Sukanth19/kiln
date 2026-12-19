#include "play_scene.h"
#include <cstdio>

using namespace kiln;

namespace {
std::unique_ptr<Scene> titleScene(Stage& stage) {
    return std::make_unique<PlayScene>(stage.scenes.front(), true, true);
}
void leave(Stage& stage) {
    if (stage.inEditor) stage.quit();
    else stage.setScene(titleScene(stage));
}
}  // namespace

void PlayScene::enter(Stage& stage) {
    world_ = std::make_unique<World>(stage.loadScene(level_), stage.assets);
    world_->requirePlayable();
    auto here = std::find(stage.scenes.begin(), stage.scenes.end(), level_);
    if (here != stage.scenes.end() && here + 1 != stage.scenes.end()) nextLevel_ = here[1];
    focus_ = prevFocus_ = world_->registry.get<Transform>(world_->player).position;
    stage.captureMouse(!attract_);
}

void PlayScene::update(Stage& stage, float dt) {
    if (stage.input.pressed("stats")) showStats_ = !showStats_;
    if (attract_) {
        yaw_ += 0.15f * dt;
        if (stage.input.pressed("back")) stage.quit();
        else if (stage.input.pressed("start")) stage.setScene(std::make_unique<PlayScene>(stage.scenes.front(), false, false));
        else if (world_->won && (sinceWin_ += dt) > 2) stage.setScene(titleScene(stage));
        return;
    }
    if (stage.input.pressed("back")) {
        leave(stage);
        return;
    }
    if (stage.input.pressed("restart")) {  // reads the level file again
        stage.setScene(std::make_unique<PlayScene>(level_, useBot_, false));
        return;
    }
    if (world_->won && (sinceWin_ += dt) > 2) {
        if (!nextLevel_.empty()) stage.setScene(std::make_unique<PlayScene>(nextLevel_, useBot_, false));
        else leave(stage);
        return;
    }

    yaw_ -= stage.input.axis("look_left", "look_right") * 2.2f * dt + stage.input.mouseDx() * 0.003f;
    pitch_ += stage.input.mouseDy() * 0.003f + stage.input.axis("look_down", "look_up") * 1.5f * dt;
    pitch_ = std::clamp(pitch_, 0.1f, 1.3f);
    // Movement is relative to where the camera looks.
    Vec3 forward{-std::sin(yaw_), 0, -std::cos(yaw_)}, right{std::cos(yaw_), 0, -std::sin(yaw_)};
    input_.move = normalize(forward * stage.input.axis("back_up", "forward") + right * stage.input.axis("left", "right"));
    // Stays set until a fixed step has seen it; a frame may run none.
    if (stage.input.pressed("jump")) input_.jump = true;
}

void PlayScene::fixedUpdate(Stage& stage, float dt) {
    world_->step(useBot_ ? bot_.think(*world_) : input_, dt);
    input_.jump = false;
    if (!attract_)
        for (const World::Noise& n : world_->noises) stage.playSound(n.sound, n.volume);
    prevFocus_ = focus_;
    Vec3 ball = world_->registry.get<Transform>(world_->player).position;
    if (length(ball - focus_) > 12) focus_ = prevFocus_ = ball;  // respawned
    focus_ = lerp(focus_, ball, 1 - std::exp(-10 * dt));
}

Camera PlayScene::camera(float alpha) const {
    Camera c;
    c.target = lerp(prevFocus_, focus_, alpha) + Vec3{0, 0.8f, 0};
    float flat = std::cos(pitch_);
    c.position = c.target + Vec3{std::sin(yaw_) * flat, std::sin(pitch_), std::cos(yaw_) * flat} * 9.0f;
    return c;
}

void PlayScene::render(Stage& stage, float alpha) {
    Renderer& r = stage.renderer;
    renderEntities(r, world_->registry, alpha);

    const float w = float(stage.width()), h = float(stage.height());
    const float px = std::max(1.0f, std::floor(h / 240));  // one font pixel
    const Vec3 white{1, 1, 1}, gold{1, 0.85f, 0.35f};
    auto centered = [&](float y, float size, const std::string& s, Vec3 color) {
        float x = std::floor((w - Renderer::textWidth(s, size)) / 2);
        r.text(x + size * 0.6f, y + size * 0.6f, size, s, {0.05f, 0.06f, 0.12f});
        r.text(x, y, size, s, color);
    };

    if (attract_) {
        r.rect(0, 0, w, h, {0.03f, 0.04f, 0.10f}, 0.35f);
        centered(h * 0.26f, px * 5, "MARBLE", gold);
        centered(h * 0.26f + px * 46, px, "MADE WITH THE KILN ENGINE", white);
        centered(h * 0.70f, px * 2, "PRESS ENTER TO PLAY", white);
        centered(h * 0.70f + px * 26, px, "WASD MOVE   SPACE JUMP   MOUSE OR ARROWS LOOK", white);
        centered(h * 0.70f + px * 38, px, "R RESTART   F3 STATS   ESC QUIT", white);
    } else {
        char line[128];
        std::snprintf(line, sizeof line, "%s   GEMS %d/%d   TIME %.1f   FALLS %d", level_.c_str(),
                      world_->gemsTotal - world_->gemsLeft, world_->gemsTotal, double(world_->time), world_->falls);
        r.rect(0, 0, w, px * 15, {0.03f, 0.04f, 0.10f}, 0.55f);
        r.text(px * 4, px * 4, px, line, world_->gemsLeft == 0 ? gold : white);
        if (world_->won) centered(h * 0.35f, px * 4, !nextLevel_.empty() ? "LEVEL CLEAR" : "YOU WIN", gold);
    }
    if (showStats_) {
        char line[128];
        FrameStats s = r.stats();
        std::snprintf(line, sizeof line, "%.0f FPS  %zu ENTITIES  %d INSTANCES  %zu CONTACTS", double(stage.fps),
                      world_->registry.count(), s.instances, world_->physics.contacts().size());
        r.text(px * 4, h - px * 12, px, line, white);
    }
}
