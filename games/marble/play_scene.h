#pragma once
#include "bot.h"
#include "stage.h"
#include "world.h"
#include <memory>

/// Plays one level. With `attract` set the bot plays and the title is on top.
class PlayScene : public kiln::Scene {
public:
    PlayScene(std::string level, bool bot, bool attract)
        : level_(std::move(level)), useBot_(bot), attract_(attract) {}
    void enter(kiln::Stage& stage) override;
    void update(kiln::Stage& stage, float dt) override;
    void fixedUpdate(kiln::Stage& stage, float dt) override;
    void render(kiln::Stage& stage, float alpha) override;
    kiln::Camera camera(float alpha) const override;

private:
    std::string level_, nextLevel_;
    bool useBot_, attract_;
    std::unique_ptr<World> world_;
    Bot bot_;
    PlayerInput input_;
    float yaw_ = 0, pitch_ = 0.45f;
    float sinceWin_ = 0;
    bool showStats_ = false;
    kiln::Vec3 focus_, prevFocus_;  // what the camera looks at, trails the ball
};
