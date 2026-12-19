#pragma once
#include "stage.h"

/// Fly around a running scene and throw balls at it.
class SandboxScene : public kiln::Scene {
public:
    explicit SandboxScene(std::string name) : name_(std::move(name)) {}
    void enter(kiln::Stage& stage) override;
    void update(kiln::Stage& stage, float dt) override;
    void fixedUpdate(kiln::Stage& stage, float dt) override;
    void render(kiln::Stage& stage, float alpha) override;
    kiln::Camera camera(float alpha) const override;

private:
    kiln::Vec3 forward() const;
    void throwBall(kiln::Stage& stage);

    std::string name_;
    kiln::Level level_;
    kiln::Vec3 eye_{8, 6, 12};
    float yaw_ = 0, pitch_ = 0;
    std::vector<kiln::Entity> thrown_;
};
