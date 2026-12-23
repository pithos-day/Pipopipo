#include <cmath>
#include <random>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "core/reverb.hpp"

using namespace pipopipo;
using Catch::Matchers::WithinAbs;

namespace {
constexpr double sampleRate = 48000;

std::size_t at(double seconds) {
    return static_cast<std::size_t>(seconds * sampleRate);
}

double levelDb(const StereoSignal& signal, double from, double to) {
    double sum = 0;
    for (auto i = at(from); i < at(to); ++i)
        sum += std::pow(static_cast<double>(signal.left[i]), 2) +
               std::pow(static_cast<double>(signal.right[i]), 2);
    return 10 * std::log10(sum / static_cast<double>(2 * (at(to) - at(from))));
}

StereoSignal silence(double seconds) {
    return {std::vector<float>(at(seconds)), std::vector<float>(at(seconds))};
}
} // namespace

TEST_CASE("残響は指定した時間で 60 dB 下がる") {
    // 単音だと残響のうなりで測定値が揺れるため、低い音域のノイズで測る
    std::mt19937 random(1);
    std::normal_distribution<float> noise;
    for (const double decay : {1.0, 2.0, 4.0}) {
        auto input = silence(1.3 + decay);
        float smoothed = 0;
        for (std::size_t i = 0; i < at(1); ++i) {
            smoothed += 0.03f * (noise(random) - smoothed);
            input.left[i] = input.right[i] = smoothed;
        }
        const auto output = reverberate(input, sampleRate, decay);
        const double early = levelDb(output, 1.1, 1.3);
        const double late = levelDb(output, 1.1 + decay / 2, 1.3 + decay / 2);
        CAPTURE(decay);
        CHECK_THAT(early - late, WithinAbs(30, 3));
    }
}

TEST_CASE("残響の音量は長さによらず入力とほぼ同じになる") {
    std::mt19937 random(1);
    std::normal_distribution<float> noise(0, 0.1f);
    for (const double decay : {0.5, 2.0, 5.0}) {
        auto input = silence(6);
        for (std::size_t i = 0; i < input.left.size(); ++i) {
            input.left[i] = noise(random);
            input.right[i] = noise(random);
        }
        const auto output = reverberate(input, sampleRate, decay);
        CHECK_THAT(levelDb(output, 5, 6) - levelDb(input, 5, 6), WithinAbs(0, 1.5));
    }
}

TEST_CASE("無音の残響は無音で、入力より前には鳴らない") {
    auto input = silence(1);
    input.left[at(0.5)] = 1;
    const auto output = reverberate(input, sampleRate, 2);
    REQUIRE(output.left.size() == input.left.size());
    for (std::size_t i = 0; i <= at(0.5); ++i) {
        REQUIRE(output.left[i] == 0);
        REQUIRE(output.right[i] == 0);
    }
    CHECK(levelDb(output, 0.6, 1) > -120);
}
