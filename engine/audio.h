#pragma once
#include "mixer.h"
#include <SDL3/SDL.h>
#include <memory>
#include <string>

namespace kiln {

/// Plays sounds on the default device. Without one everything stays silent,
/// which is not an error.
class Audio {
public:
    explicit Audio(bool enabled);
    ~Audio();
    Audio(const Audio&) = delete;
    Audio& operator=(const Audio&) = delete;

    void play(std::shared_ptr<const Sound> sound, float volume, float pitch);
    void stopAll();
    void setMuted(bool muted);
    bool muted() const { return muted_; }

    /// Throws std::runtime_error.
    static std::shared_ptr<const Sound> loadWav(const std::string& path);

private:
    static void SDLCALL feed(void* self, SDL_AudioStream* stream, int needed, int total);
    SDL_AudioStream* stream_ = nullptr;
    Mixer mixer_;  // also used by the audio thread, so only with the stream locked
    bool muted_ = false;
};

}  // namespace kiln
