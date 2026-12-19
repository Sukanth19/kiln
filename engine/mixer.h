#pragma once
#include <memory>
#include <vector>

namespace kiln {

/// Mono samples at Mixer::kRate, from -1 to 1.
struct Sound {
    std::vector<float> samples;
};

/// Adds the playing sounds together. Knows nothing about audio devices, and
/// has no locks: whoever feeds a device with it has to take care of that.
class Mixer {
public:
    static constexpr int kRate = 48000;
    static constexpr size_t kMaxVoices = 32;

    /// With all voices busy, the one that is closest to its end makes room.
    void play(std::shared_ptr<const Sound> sound, float volume = 1, float pitch = 1);
    void stopAll() { voices_.clear(); }
    size_t playing() const { return voices_.size(); }
    /// Overwrites `out` with the next samples.
    void mix(float* out, size_t count);

    float volume = 1;

private:
    struct Voice {
        std::shared_ptr<const Sound> sound;
        double position;
        float volume, pitch;
        double left() const { return (double(sound->samples.size()) - position) / double(pitch); }
    };
    std::vector<Voice> voices_;
};

}  // namespace kiln
