#include "play_scene.h"
#include <cstdio>

using namespace kiln;

void PlayScene::enter(App& app) {
    std::string file = app.assets().path("levels/level" + std::to_string(level_) + ".scene");
    world_ = std::make_unique<World>(loadScene(file), [&](const std::string& name) { return app.assets().mesh(name); });
    focus_ = prevFocus_ = world_->registry.get<Transform>(world_->player).position;
    app.captureMouse(!attract_);
}

void PlayScene::update(App& app, float dt) {
    if (app.input.pressed("stats")) showStats_ = !showStats_;
    if (attract_) {
        yaw_ += 0.15f * dt;
        if (app.input.pressed("back")) app.quit();
        else if (app.input.pressed("start")) app.setScene(std::make_unique<PlayScene>(1, false, false));
        else if (world_->won && (sinceWin_ += dt) > 2) app.setScene(std::make_unique<PlayScene>(1, true, true));
        return;
    }
    if (app.input.pressed("back")) {
        app.setScene(std::make_unique<PlayScene>(1, true, true));
        return;
    }
    if (app.input.pressed("restart")) {  // reads the level file again
        app.setScene(std::make_unique<PlayScene>(level_, useBot_, false));
        return;
    }
    if (world_->won && (sinceWin_ += dt) > 2) {
        if (level_ < kLevelCount) app.setScene(std::make_unique<PlayScene>(level_ + 1, useBot_, false));
        else app.setScene(std::make_unique<PlayScene>(1, true, true));
        return;
    }

    yaw_ -= app.input.axis("look_left", "look_right") * 2.2f * dt + app.input.mouseDx() * 0.003f;
    pitch_ += app.input.mouseDy() * 0.003f + app.input.axis("look_down", "look_up") * 1.5f * dt;
    pitch_ = std::clamp(pitch_, 0.1f, 1.3f);
    // Movement is relative to where the camera looks.
    Vec3 forward{-std::sin(yaw_), 0, -std::cos(yaw_)}, right{std::cos(yaw_), 0, -std::sin(yaw_)};
    input_.move = normalize(forward * app.input.axis("back_up", "forward") + right * app.input.axis("left", "right"));
    // Stays set until a fixed step has seen it; a frame may run none.
    if (app.input.pressed("jump")) input_.jump = true;
}

void PlayScene::fixedUpdate(App&, float dt) {
    world_->step(useBot_ ? bot_.think(*world_) : input_, dt);
    input_.jump = false;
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

void PlayScene::render(App& app, float alpha) {
    Renderer& r = app.renderer();
    renderEntities(r, world_->registry, alpha);

    const float w = float(app.width()), h = float(app.height());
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
        char line[96];
        std::snprintf(line, sizeof line, "LEVEL %d   GEMS %d/%d   TIME %.1f   FALLS %d", level_,
                      world_->gemsTotal - world_->gemsLeft, world_->gemsTotal, double(world_->time), world_->falls);
        r.rect(0, 0, w, px * 15, {0.03f, 0.04f, 0.10f}, 0.55f);
        r.text(px * 4, px * 4, px, line, world_->gemsLeft == 0 ? gold : white);
        if (world_->won) centered(h * 0.35f, px * 4, level_ < kLevelCount ? "LEVEL CLEAR" : "YOU WIN", gold);
    }
    if (showStats_) {
        char line[96];
        FrameStats s = r.stats();
        std::snprintf(line, sizeof line, "%.0f FPS  %zu ENTITIES  %d INSTANCES  %zu CONTACTS", double(app.fps()),
                      world_->registry.count(), s.instances, world_->physics.contacts().size());
        r.text(px * 4, h - px * 12, px, line, white);
    }
}
