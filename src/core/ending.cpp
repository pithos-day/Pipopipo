#include "core/ending.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <set>

namespace pipopipo {
namespace {

using Mode = Ending::Mode;

constexpr double loopTailFadeSeconds = 0.5;
// reverbSeconds は 60 dB 下がるまでの時間。重ねても分からない 90 dB まで待つ
constexpr double reverbTailScale = 1.5;
constexpr std::uint8_t sustainPedal = 64;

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
    const bool loops = score.end && score.end->mode == Mode::loop;
    return samplesToPlay(score) + (loops ? toSamples(score.reverbSeconds * reverbTailScale) : 0);
}

void fadeLoopTail(StereoSignal& signal, const Score& score) {
    if (score.end && score.end->mode == Mode::loop)
        fadeOut(signal, std::min(loopTailFadeSeconds, score.tailSeconds));
}

void applyEnding(StereoSignal& signal, const Score& score) {
    if (!score.end)
        return;
    if (score.end->mode == Mode::loop) {
        const auto length = toSamples(score.end->seconds);
        fold(signal.left, length);
        fold(signal.right, length);
        return;
    }
    const auto length = toSamples(score.end->seconds + score.tailSeconds);
    signal.left.resize(length);
    signal.right.resize(length);
    fadeOut(signal, score.end->fadeSeconds);
}

std::vector<MidiEvent> cutEvents(const std::vector<MidiEvent>& events, double seconds) {
    std::vector<MidiEvent> result;
    std::set<std::uint8_t> sounding;
    bool usesPedal = false;
    for (const auto& event : events) {
        if (event.seconds >= seconds)
            break;
        result.push_back(event);
        const auto kind = event.data[0];
        if (kind == 0x90)
            sounding.insert(event.data[1]);
        else if (kind == 0x80)
            sounding.erase(event.data[1]);
        else if (kind == 0xB0 && event.data[1] == sustainPedal)
            usesPedal = true;
    }
    if (usesPedal)
        result.push_back({seconds, {0xB0, sustainPedal, 0}});
    for (const auto pitch : sounding)
        result.push_back({seconds, {0x80, pitch, 0}});
    return result;
}

} // namespace pipopipo
