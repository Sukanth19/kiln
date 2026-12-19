#include "audio.h"
#include <algorithm>
#include <stdexcept>

namespace kiln {

Audio::Audio(bool enabled) {
    if (!enabled) return;
    const SDL_AudioSpec spec{SDL_AUDIO_F32, 1, Mixer::kRate};
    if (SDL_InitSubSystem(SDL_INIT_AUDIO))
        stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, feed, this);
    if (stream_) SDL_ResumeAudioStreamDevice(stream_);
    else SDL_Log("no sound: %s", SDL_GetError());
}

Audio::~Audio() {
    if (stream_) SDL_DestroyAudioStream(stream_);  // also waits for the callback
}

void SDLCALL Audio::feed(void* self, SDL_AudioStream* stream, int needed, int) {
    Audio& audio = *static_cast<Audio*>(self);  // sdl holds the lock in here
    float buffer[512];
    for (int left = needed / int(sizeof(float)); left > 0;) {
        const int count = std::min(left, 512);
        audio.mixer_.mix(buffer, size_t(count));
        SDL_PutAudioStreamData(stream, buffer, count * int(sizeof(float)));
        left -= count;
    }
}

void Audio::play(std::shared_ptr<const Sound> sound, float volume, float pitch) {
    if (!stream_) return;
    SDL_LockAudioStream(stream_);
    mixer_.play(std::move(sound), volume, pitch);
    SDL_UnlockAudioStream(stream_);
}

void Audio::stopAll() {
    if (!stream_) return;
    SDL_LockAudioStream(stream_);
    mixer_.stopAll();
    SDL_UnlockAudioStream(stream_);
}

void Audio::setMuted(bool muted) {
    muted_ = muted;
    if (!stream_) return;
    SDL_LockAudioStream(stream_);
    mixer_.volume = muted ? 0.0f : 1.0f;
    SDL_UnlockAudioStream(stream_);
}

std::shared_ptr<const Sound> Audio::loadWav(const std::string& path) {
    SDL_AudioSpec from{};
    Uint8 *raw = nullptr, *converted = nullptr;
    Uint32 size = 0;
    if (!SDL_LoadWAV(path.c_str(), &from, &raw, &size))
        throw std::runtime_error("cannot load sound " + path + ": " + SDL_GetError());
    const SDL_AudioSpec to{SDL_AUDIO_F32, 1, Mixer::kRate};
    int length = 0;
    const bool ok = SDL_ConvertAudioSamples(&from, raw, int(size), &to, &converted, &length);
    SDL_free(raw);
    if (!ok) throw std::runtime_error("cannot convert sound " + path + ": " + SDL_GetError());
    auto sound = std::make_shared<Sound>();
    const float* samples = reinterpret_cast<const float*>(converted);
    sound->samples.assign(samples, samples + size_t(length) / sizeof(float));
    SDL_free(converted);
    return sound;
}

}  // namespace kiln
