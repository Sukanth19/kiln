#pragma once
#include <SDL3/SDL.h>
#include <map>
#include <string>
#include <vector>

namespace kiln {

/// Games ask about actions ("jump"), not keys, so controls live in one place.
class Input {
public:
    void bind(const std::string& action, std::vector<SDL_Scancode> keys) { bindings_[action] = std::move(keys); }
    bool held(const std::string& action) const;
    bool pressed(const std::string& action) const;  // went down this frame
    /// -1, 0 or 1 from a pair of actions.
    float axis(const std::string& negative, const std::string& positive) const {
        return float(held(positive)) - float(held(negative));
    }
    /// Direct access by key name, for scripts: "a", "space", "left".
    bool keyHeld(const std::string& name) const;
    std::vector<std::string> keysPressed() const;
    static std::string keyName(const std::string& name);  // one spelling for each key
    float mouseDx() const { return mouseDx_; }
    float mouseDy() const { return mouseDy_; }

    // Called by whoever runs the game.
    void beginFrame();
    void handle(const SDL_Event& event);
    void releaseAll();

private:
    bool any(const std::string& action, const bool (&keys)[SDL_SCANCODE_COUNT]) const;
    std::map<std::string, std::vector<SDL_Scancode>> bindings_;
    bool down_[SDL_SCANCODE_COUNT] = {};
    bool pressed_[SDL_SCANCODE_COUNT] = {};
    float mouseDx_ = 0, mouseDy_ = 0;
};

}  // namespace kiln
