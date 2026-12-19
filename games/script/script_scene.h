#pragma once
#include "script.h"
#include "stage.h"
#include <memory>

/// A game whose rules are all in lua: scripts move things, aim the camera and
/// draw the text.
class ScriptScene : public kiln::Scene {
public:
    explicit ScriptScene(std::string name) : name_(std::move(name)) {}
    void enter(kiln::Stage& stage) override;
    void update(kiln::Stage& stage, float dt) override;
    void fixedUpdate(kiln::Stage& stage, float dt) override;
    void render(kiln::Stage& stage, float alpha) override;
    kiln::Camera camera(float alpha) const override;

private:
    std::string name_;
    kiln::Level level_;
    std::unique_ptr<kiln::ScriptHost> scripts_;  // after level_, which it uses
    kiln::Camera now_, before_;
    bool aimed_ = false;
    kiln::Vec3 mouse_;
    std::vector<std::string> pressed_;  // since the last fixed step
};
