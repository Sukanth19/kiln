#include "input.h"
#include <algorithm>
#include <iterator>

namespace kiln {

bool Input::any(const std::string& action, const bool (&keys)[SDL_SCANCODE_COUNT]) const {
    auto it = bindings_.find(action);
    return it != bindings_.end() &&
           std::any_of(it->second.begin(), it->second.end(), [&](SDL_Scancode k) { return keys[k]; });
}
bool Input::held(const std::string& action) const { return any(action, down_); }
bool Input::pressed(const std::string& action) const { return any(action, pressed_); }

void Input::releaseAll() { std::fill(std::begin(down_), std::end(down_), false); }

void Input::beginFrame() {
    std::fill(std::begin(pressed_), std::end(pressed_), false);
    mouseDx_ = mouseDy_ = 0;
}

void Input::handle(const SDL_Event& e) {
    if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
        down_[e.key.scancode] = pressed_[e.key.scancode] = true;
    } else if (e.type == SDL_EVENT_KEY_UP) {
        down_[e.key.scancode] = false;
    } else if (e.type == SDL_EVENT_MOUSE_MOTION) {
        mouseDx_ += e.motion.xrel;
        mouseDy_ += e.motion.yrel;
    } else if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
        releaseAll();  // the key up goes elsewhere
    }
}

}  // namespace kiln
