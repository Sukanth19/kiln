#pragma once
#include "app.h"
#include "bot.h"
#include "world.h"
#include <memory>

constexpr int kLevelCount = 3;

/// Plays one level. With `attract` set the bot plays and the title is on top.
class PlayScene : public kiln::Scene {
public:
    PlayScene(int level, bool bot, bool attract) : level_(level), useBot_(bot), attract_(attract) {}
    void enter(kiln::App& app) override;
    void update(kiln::App& app, float dt) override;
    void fixedUpdate(kiln::App& app, float dt) override;
    void render(kiln::App& app, float alpha) override;
    kiln::Camera camera(float alpha) const override;

private:
    int level_;
    bool useBot_, attract_;
    std::unique_ptr<World> world_;
    Bot bot_;
    PlayerInput input_;
    float yaw_ = 0, pitch_ = 0.45f;
    float sinceWin_ = 0;
    bool showStats_ = false;
    kiln::Vec3 focus_, prevFocus_;  // what the camera looks at, trails the ball
};
