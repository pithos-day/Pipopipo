#include "core/filter.hpp"

#include <cmath>
#include <numbers>

namespace pipopipo {
namespace {

Biquad normalize(double b0, double b1, double b2, double a0, double a1, double a2) {
    return {b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0};
}

void process(std::vector<float>& channel, const Biquad& filter, bool loops) {
    double state1 = 0;
    double state2 = 0;
    const auto step = [&](double input) {
        const double output = filter.b0 * input + state1;
        state1 = filter.b1 * input - filter.a1 * output + state2;
        state2 = filter.b2 * input - filter.a2 * output;
        return output;
    };
    if (loops)
        for (const float value : channel)
            step(static_cast<double>(value));
    for (float& value : channel)
        value = static_cast<float>(step(static_cast<double>(value)));
}

} // namespace

// 係数は RBJ の Audio EQ Cookbook による
Biquad highpass(double hz) {
    const double w = 2 * std::numbers::pi * hz / sampleRate;
    const double alpha = std::sin(w) / std::numbers::sqrt2;
    const double c = std::cos(w);
    return normalize((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + alpha, -2 * c, 1 - alpha);
}

Biquad peaking(double hz, double gainDb, double q) {
    const double w = 2 * std::numbers::pi * hz / sampleRate;
    const double alpha = std::sin(w) / (2 * q);
    const double c = std::cos(w);
    const double a = std::pow(10, gainDb / 40);
    return normalize(1 + alpha * a, -2 * c, 1 - alpha * a, 1 + alpha / a, -2 * c, 1 - alpha / a);
}

void applyFilter(StereoSignal& signal, const Biquad& filter, bool loops) {
    process(signal.left, filter, loops);
    process(signal.right, filter, loops);
}

} // namespace pipopipo
