#include "core/ending.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace pipopipo {
namespace {

constexpr double loopTailFadeSeconds = 0.5;
// reverbSeconds は 60 dB 下がるまでの時間。重ねても分からない 90 dB まで待つ
constexpr double reverbTailScale = 1.5;

std::size_t toSamples(double seconds) {
    return static_cast<std::size_t>(std::lround(seconds * sampleRate));
}

void fadeOut(StereoSignal& signal, double seconds) {
    const auto length = std::min(toSamples(seconds), signal.size());
    const auto start = signal.size() - length;
    for (std::size_t i = 0; i < length; ++i) {
        const double phase = static_cast<double>(i + 1) / static_cast<double>(length);
        const auto gain = static_cast<float>(std::pow(std::cos(phase * std::numbers::pi / 2), 2));
        signal.left[start + i] *= gain;
        signal.right[start + i] *= gain;
    }
}

void fold(std::vector<float>& channel, std::size_t length) {
    for (std::size_t i = length; i < channel.size(); ++i)
        channel[i % length] += channel[i];
    channel.resize(length);
}

} // namespace

std::size_t samplesToPlay(const Score& score) {
    return static_cast<std::size_t>(std::ceil(durationSeconds(score) * sampleRate));
}

std::size_t samplesToReverberate(const Score& score) {
    return samplesToPlay(score) + (score.loops() ? toSamples(score.reverbSeconds * reverbTailScale) : 0);
}

void fadeLoopTail(StereoSignal& signal, const Score& score) {
    if (score.loops())
        fadeOut(signal, std::min(loopTailFadeSeconds, score.tailSeconds));
}

void fitLength(StereoSignal& signal, const Score& score) {
    if (!score.end)
        return;
    if (score.loops()) {
        const auto length = toSamples(score.end->seconds);
        fold(signal.left, length);
        fold(signal.right, length);
        return;
    }
    const auto length = toSamples(score.end->seconds + score.tailSeconds);
    signal.left.resize(length);
    signal.right.resize(length);
}

void fadeEnding(StereoSignal& signal, const Score& score) {
    if (score.end && !score.loops())
        fadeOut(signal, score.end->fadeSeconds);
}

} // namespace pipopipo
