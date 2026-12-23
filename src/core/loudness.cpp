#include "core/loudness.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "core/filter.hpp"

namespace pipopipo {
namespace {

// BS.1770 の聴感補正 (48 kHz)
constexpr Biquad headShelf{1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241,
                           0.73248077421585};
constexpr Biquad lowCut{1, -2, 1, -1.99004745483398, 0.99007225036621};
constexpr double absoluteGate = -70;
constexpr double relativeGate = -10;

double toLufs(double power) {
    return std::max(silentLufs, -0.691 + 10 * std::log10(std::max(power, 1e-30)));
}

double toPower(double lufs) {
    return std::pow(10, (lufs + 0.691) / 10);
}

double meanAbove(const std::vector<double>& curve, double threshold) {
    double sum = 0;
    int count = 0;
    for (const double value : curve)
        if (value > threshold) {
            sum += toPower(value);
            ++count;
        }
    return count > 0 ? toLufs(sum / count) : silentLufs;
}

// 標本と標本の間の 3 点を求める補間フィルター
constexpr int phases = 4;
constexpr int halfTaps = 16;
using Taps = std::array<float, 2 * halfTaps>;

std::array<Taps, phases - 1> makeInterpolators() {
    std::array<Taps, phases - 1> result{};
    for (int phase = 1; phase < phases; ++phase)
        for (int tap = 0; tap < 2 * halfTaps; ++tap) {
            const double x = tap - (halfTaps - 1) - static_cast<double>(phase) / phases;
            const double window = std::pow(std::cos(std::numbers::pi * x / (2 * halfTaps)), 2);
            const double sinc = std::sin(std::numbers::pi * x) / (std::numbers::pi * x);
            result[static_cast<std::size_t>(phase - 1)][static_cast<std::size_t>(tap)] =
                static_cast<float>(sinc * window);
        }
    return result;
}

void raiseToPeaks(std::vector<float>& envelope, const std::vector<float>& channel, bool loops) {
    static const auto interpolators = makeInterpolators();
    const auto length = channel.size();
    // 端の外は、くり返す曲では反対側の端、そうでなければ無音
    std::vector<float> padded(length + 2 * halfTaps);
    std::copy(channel.begin(), channel.end(), padded.begin() + halfTaps);
    if (loops)
        for (std::size_t i = 0; i < halfTaps; ++i) {
            padded[i] = channel[(length - halfTaps % length + i) % length];
            padded[halfTaps + length + i] = channel[i % length];
        }
    for (std::size_t i = 0; i < length; ++i) {
        float peak = std::abs(channel[i]);
        const float* input = padded.data() + i + 1;
        for (const auto& taps : interpolators) {
            float value = 0;
            for (std::size_t tap = 0; tap < taps.size(); ++tap)
                value += taps[tap] * input[tap];
            peak = std::max(peak, std::abs(value));
        }
        // 間の点は、両隣の標本のどちらを下げるときにも効かせる
        envelope[i] = std::max(envelope[i], peak);
        if (i + 1 < length)
            envelope[i + 1] = std::max(envelope[i + 1], peak);
        else if (loops)
            envelope[0] = std::max(envelope[0], peak);
    }
}

} // namespace

std::vector<double> loudnessCurve(const StereoSignal& signal, double windowSeconds, double hopSeconds,
                                  bool loops) {
    const auto length = signal.size();
    if (length == 0)
        return {};
    auto weighted = signal;
    applyFilter(weighted, headShelf, loops);
    applyFilter(weighted, lowCut, loops);
    std::vector<double> total(length + 1);
    for (std::size_t i = 0; i < length; ++i) {
        const auto left = static_cast<double>(weighted.left[i]);
        const auto right = static_cast<double>(weighted.right[i]);
        total[i + 1] = total[i] + left * left + right * right;
    }
    const auto window = std::min(length, static_cast<std::size_t>(std::lround(windowSeconds * sampleRate)));
    const auto hop = static_cast<std::size_t>(std::lround(hopSeconds * sampleRate));
    std::vector<double> curve;
    for (std::size_t start = 0; loops ? start < length : start + window <= length; start += hop) {
        const auto end = start + window;
        const double sum =
            end <= length ? total[end] - total[start] : total[length] - total[start] + total[end - length];
        curve.push_back(toLufs(sum / static_cast<double>(window)));
    }
    return curve;
}

double integratedLoudness(const StereoSignal& signal, bool loops) {
    const auto curve = loudnessCurve(signal, 0.4, 0.1, loops);
    const double ungated = meanAbove(curve, absoluteGate);
    return meanAbove(curve, std::max(absoluteGate, ungated + relativeGate));
}

std::vector<float> truePeakEnvelope(const StereoSignal& signal, bool loops) {
    std::vector<float> envelope(signal.size());
    raiseToPeaks(envelope, signal.left, loops);
    raiseToPeaks(envelope, signal.right, loops);
    return envelope;
}

double truePeakDb(const StereoSignal& signal, bool loops) {
    const auto envelope = truePeakEnvelope(signal, loops);
    const float peak = envelope.empty() ? 0 : *std::max_element(envelope.begin(), envelope.end());
    return 20 * std::log10(std::max(1e-6, static_cast<double>(peak)));
}

} // namespace pipopipo
