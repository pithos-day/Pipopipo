#pragma once

#include <cstddef>
#include <utility>
#include <vector>

namespace pipopipo {

inline constexpr double sampleRate = 48000;

struct StereoSignal {
    std::vector<float> left;
    std::vector<float> right;

    StereoSignal() = default;
    explicit StereoSignal(std::size_t samples) : left(samples), right(samples) {}
    StereoSignal(std::vector<float> leftToUse, std::vector<float> rightToUse)
        : left(std::move(leftToUse)), right(std::move(rightToUse)) {}

    std::size_t size() const { return left.size(); }
};

// 絶対値の最大
float peakOf(const StereoSignal& signal);
void applyGain(StereoSignal& signal, float gain);
// 長さが違うときは、重なるところだけを足す
void addTo(StereoSignal& target, const StereoSignal& source, float gain = 1);

} // namespace pipopipo
