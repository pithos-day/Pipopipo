#include "core/signal.hpp"

#include <algorithm>
#include <cmath>

namespace pipopipo {

float peakOf(const StereoSignal& signal) {
    float peak = 0;
    for (const auto* channel : {&signal.left, &signal.right})
        for (const float value : *channel)
            peak = std::max(peak, std::abs(value));
    return peak;
}

void applyGain(StereoSignal& signal, float gain) {
    for (auto* channel : {&signal.left, &signal.right})
        for (float& value : *channel)
            value *= gain;
}

void addTo(StereoSignal& target, const StereoSignal& source, float gain) {
    const auto samples = std::min(target.size(), source.size());
    for (std::size_t i = 0; i < samples; ++i) {
        target.left[i] += source.left[i] * gain;
        target.right[i] += source.right[i] * gain;
    }
}

} // namespace pipopipo
