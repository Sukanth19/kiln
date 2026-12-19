#include "mixer.h"
#include <algorithm>
#include <cmath>

namespace kiln {

void Mixer::play(std::shared_ptr<const Sound> sound, float soundVolume, float pitch) {
    if (!sound || sound->samples.empty() || !(soundVolume > 0) || !std::isfinite(pitch)) return;
    if (voices_.size() >= kMaxVoices)
        voices_.erase(std::min_element(voices_.begin(), voices_.end(),
                                       [](const Voice& a, const Voice& b) { return a.left() < b.left(); }));
    voices_.push_back({std::move(sound), 0, std::min(soundVolume, 4.0f), std::clamp(pitch, 0.1f, 8.0f)});
}

void Mixer::mix(float* out, size_t count) {
    std::fill(out, out + count, 0.0f);
    for (Voice& v : voices_) {
        const std::vector<float>& s = v.sound->samples;
        for (size_t i = 0; i < count; ++i) {
            const size_t at = size_t(v.position);
            if (at >= s.size()) break;
            const float next = at + 1 < s.size() ? s[at + 1] : 0;
            out[i] += (s[at] + (next - s[at]) * float(v.position - double(at))) * v.volume;
            v.position += double(v.pitch);
        }
    }
    std::erase_if(voices_, [](const Voice& v) { return v.position >= double(v.sound->samples.size()); });
    // A soft limit: quiet sounds pass almost unchanged, many loud ones do not crackle.
    for (size_t i = 0; i < count; ++i) out[i] = std::tanh(out[i] * volume);
}

}  // namespace kiln
