#include "core/reverb.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace pipopipo {
namespace {

constexpr int lineCount = 8;
// 互いに倍数の関係にならない長さにして、特定の音だけが響くのを防ぐ
constexpr std::array<double, lineCount> lineSeconds{0.0299, 0.0334, 0.0389, 0.0428,
                                                    0.0469, 0.0500, 0.0545, 0.0583};
constexpr std::array<double, 4> diffuserSeconds{0.0030, 0.0022, 0.0079, 0.0058};
constexpr double rightDiffuserScale = 1.07;
constexpr double preDelaySeconds = 0.02;
constexpr double lowCutHz = 120;
constexpr double highDamping = 0.25;
constexpr double diffusion = 0.6;
constexpr double pi = 3.14159265358979323846;

class Delay {
public:
    Delay(double seconds, double sampleRate)
        : buffer(static_cast<std::size_t>(std::max(1L, std::lround(seconds * sampleRate)))) {}

    double read() const { return buffer[position]; }

    void write(double value) {
        buffer[position] = value;
        position = (position + 1) % buffer.size();
    }

    std::size_t size() const { return buffer.size(); }

private:
    std::vector<double> buffer;
    std::size_t position = 0;
};

// 1 チャンネルぶんの前処理: 低音を削り、初期の遅れを付け、オールパスで音の粒を細かくする
class InputStage {
public:
    InputStage(double sampleRate, double scale)
        : lowCut(1 - std::exp(-2 * pi * lowCutHz / sampleRate)), preDelay(preDelaySeconds, sampleRate) {
        for (const auto seconds : diffuserSeconds)
            diffusers.emplace_back(seconds * scale, sampleRate);
    }

    double process(double input) {
        low += lowCut * (input - low);
        double value = preDelay.read();
        preDelay.write(input - low);
        for (auto& diffuser : diffusers) {
            const double delayed = diffuser.read();
            const double stored = value + diffusion * delayed;
            diffuser.write(stored);
            value = delayed - diffusion * stored;
        }
        return value;
    }

private:
    double lowCut;
    double low = 0;
    Delay preDelay;
    std::vector<Delay> diffusers;
};

// Feedback Delay Network。8 本の遅延の出力を Householder 行列で混ぜて戻す
class Network {
public:
    Network(double sampleRate, double decaySeconds)
        : left(sampleRate, 1), right(sampleRate, rightDiffuserScale) {
        for (std::size_t i = 0; i < lineCount; ++i) {
            lines.emplace_back(lineSeconds[i], sampleRate);
            gains[i] = std::pow(10, -3 * static_cast<double>(lines[i].size()) / sampleRate / decaySeconds);
        }
    }

    std::array<double, 2> process(double inputLeft, double inputRight) {
        const std::array<double, 2> input{left.process(inputLeft), right.process(inputRight)};
        std::array<double, lineCount> outputs{};
        double sum = 0;
        for (std::size_t i = 0; i < lineCount; ++i) {
            damped[i] += (1 - highDamping) * (lines[i].read() - damped[i]);
            outputs[i] = damped[i] * gains[i];
            sum += outputs[i];
        }
        std::array<double, 2> result{};
        for (std::size_t i = 0; i < lineCount; ++i) {
            const auto channel = i % 2;
            const double sign = i % 4 < 2 ? 1 : -1;
            lines[i].write(outputs[i] - sum * 2 / lineCount + input[channel]);
            result[channel] += sign * outputs[i];
        }
        return result;
    }

private:
    InputStage left;
    InputStage right;
    std::vector<Delay> lines;
    std::array<double, lineCount> gains{};
    std::array<double, lineCount> damped{};
};

// インパルス応答のエネルギーを 1 にする倍率
double normalization(double sampleRate, double decaySeconds) {
    Network network(sampleRate, decaySeconds);
    const auto samples = static_cast<int>(sampleRate * (decaySeconds + 0.2));
    double energy = 0;
    for (int i = 0; i < samples; ++i) {
        const auto [a, b] = network.process(i == 0 ? 1 : 0, 0);
        energy += a * a + b * b;
    }
    return 1 / std::sqrt(energy);
}

} // namespace

StereoSignal reverberate(const StereoSignal& input, double sampleRate, double decaySeconds) {
    const auto scale = normalization(sampleRate, decaySeconds);
    Network network(sampleRate, decaySeconds);
    StereoSignal output;
    output.left.reserve(input.left.size());
    output.right.reserve(input.left.size());
    for (std::size_t i = 0; i < input.left.size(); ++i) {
        const auto [left, right] =
            network.process(static_cast<double>(input.left[i]), static_cast<double>(input.right[i]));
        output.left.push_back(static_cast<float>(left * scale));
        output.right.push_back(static_cast<float>(right * scale));
    }
    return output;
}

} // namespace pipopipo
