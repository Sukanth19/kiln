#pragma once
#include "project.h"
#include "renderer.h"
#include <map>
#include <string>

/// Small pictures for the panels, each one made once.
class Pictures {
public:
    explicit Pictures(kiln::Renderer& renderer) : renderer_(renderer) {}
    ~Pictures() { clear(); }
    Pictures(const Pictures&) = delete;
    Pictures& operator=(const Pictures&) = delete;

    static constexpr int kWidth = 480, kHeight = 270;  // of a scene

    /// Opengl textures for imgui, 0 if there is none.
    unsigned ofFile(const std::string& png);
    /// The start scene of a project. Draws at most one per frame, so a long
    /// list does not make the first frame slow. Until then it is 0.
    unsigned ofProject(const kiln::Project& project);
    void beginFrame() { drewOne_ = false; }
    void clear();

private:
    unsigned drawProject(const kiln::Project& project);
    kiln::Renderer& renderer_;
    std::map<std::string, unsigned> made_;
    bool drewOne_ = false;
};
