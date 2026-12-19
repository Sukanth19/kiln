#pragma once
#include "app.h"
#include "game_type.h"
#include "project.h"

/// Runs a project in the whole window, without the editor.
class Player : public kiln::Client {
public:
    /// An empty scene starts at the title. Throws std::runtime_error.
    Player(kiln::App& app, const kiln::Project& project, const std::string& scene, bool bot);
    void event(kiln::App& app, const SDL_Event& event) override;
    void frame(kiln::App& app, float dt) override;
    bool finished() const { return stage_.finished(); }

private:
    kiln::Assets assets_;
    kiln::Stage stage_;
};
