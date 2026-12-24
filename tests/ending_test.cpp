#include <algorithm>
#include <cmath>
#include <random>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "core/ending.hpp"
#include "core/layer.hpp"
#include "core/midi.hpp"
#include "core/reverb.hpp"
#include "core/score_reader.hpp"
#include "score_error.hpp"

using namespace pipopipo;
using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::WithinAbs;

namespace {
std::string jsonWith(const std::string& end) {
    return R"({"tempo": 60, "tailSeconds": 1, "reverbSeconds": 1, )" + end +
           R"("tracks": [{"name": "a", "instrument": "x", "notes": [[0, 1, 60, 100], [3, 3, 62, 100]]}]})";
}

Score scoreWith(const std::string& end) {
    return parseScore(jsonWith(end));
}

std::string errorOf(const std::string& end) {
    return scoreErrorOf(jsonWith(end));
}

StereoSignal ones(std::size_t samples) {
    StereoSignal signal(samples);
    std::fill(signal.left.begin(), signal.left.end(), 1.0f);
    std::fill(signal.right.begin(), signal.right.end(), 1.0f);
    return signal;
}
void applyEnding(StereoSignal& signal, const Score& score) {
    fitLength(signal, score);
    fadeEnding(signal, score);
}
} // namespace

TEST_CASE("end がなければ、最後の音に余韻を付けて何も変えない") {
    const auto score = scoreWith("");
    CHECK(samplesToPlay(score) == 7 * 48000);
    CHECK(samplesToReverberate(score) == 7 * 48000);
    auto signal = ones(7 * 48000);
    fadeLoopTail(signal, score);
    applyEnding(signal, score);
    CHECK(signal.left == ones(7 * 48000).left);
}

TEST_CASE("natural は指定した長さと余韻を残してフェードする") {
    const auto score = scoreWith(R"("end": {"mode": "natural", "seconds": 4.5, "fadeSeconds": 2}, )");
    auto signal = ones(samplesToPlay(score));
    applyEnding(signal, score);
    REQUIRE(signal.size() == 5.5 * 48000);
    CHECK(signal.left[static_cast<std::size_t>(3.49 * 48000)] == 1);
    CHECK_THAT(signal.right[static_cast<std::size_t>(4.5 * 48000)], WithinAbs(0.5, 1e-3));
    CHECK_THAT(signal.left.back(), WithinAbs(0, 1e-6));
}

TEST_CASE("loop は長さを過ぎた音を頭に重ね、長さをちょうどに揃える") {
    const auto score = scoreWith(R"("end": {"mode": "loop", "seconds": 2}, )");
    REQUIRE(samplesToPlay(score) == 7 * 48000);
    StereoSignal signal(samplesToPlay(score));
    signal.left[100] = 1;
    signal.left[2 * 48000 + 100] = 2;
    signal.left[6 * 48000 + 100] = 4;
    applyEnding(signal, score);
    REQUIRE(signal.size() == 2 * 48000);
    CHECK(signal.left[100] == 7);
}

TEST_CASE("loop の残響は、くり返し鳴らし続けたときの残響と同じになる") {
    const auto score = scoreWith(R"("end": {"mode": "loop", "seconds": 6}, )");
    std::mt19937 random(1);
    std::normal_distribution<float> noise(0, 0.1f);
    const std::size_t length = 6 * 48000;
    StereoSignal once(samplesToReverberate(score));
    StereoSignal repeated(length * 3);
    for (std::size_t i = 0; i < length; ++i) {
        once.left[i] = noise(random);
        once.right[i] = noise(random);
        for (std::size_t k = 0; k < 3; ++k) {
            repeated.left[k * length + i] = once.left[i];
            repeated.right[k * length + i] = once.right[i];
        }
    }
    auto folded = reverberate(once, 1);
    applyEnding(folded, score);
    const auto steady = reverberate(repeated, 1);
    float worst = 0;
    for (std::size_t i = 0; i < length; ++i)
        worst = std::max(worst, std::abs(folded.left[i] - steady.left[2 * length + i]));
    CHECK(worst < 1e-4f);
}

TEST_CASE("cut は鳴っている音を止め、後の音を捨てる") {
    Track track;
    track.notes = {{0, 8, 60, 100}, {1, 1, 62, 100}, {4, 1, 64, 100}, {5, 1, 65, 100}};
    track.controls[64] = {{0, 127}, {6, 127}};
    const auto events = cutEvents(toMidiEvents(splitLayers(track, 60).at(0), 60), 4);
    std::vector<int> offs;
    for (const auto& event : events) {
        CHECK(event.seconds <= 4);
        CHECK_FALSE((event.data[0] == noteOnStatus && event.data[1] >= 64));
        if (event.seconds == 4)
            offs.push_back(event.data[0] * 1000 + event.data[1]);
    }
    CHECK(offs == std::vector<int>{controlChangeStatus * 1000 + 64, noteOffStatus * 1000 + 60});
}

TEST_CASE("終わり方の間違いと、鳴らない音を伝える") {
    CHECK_THAT(errorOf(R"("end": {"mode": "stop"}, )"),
               ContainsSubstring("end.mode:") && ContainsSubstring("end.seconds:"));
    CHECK_THAT(errorOf(R"("end": {"mode": "loop", "seconds": 4, "fadeSeconds": 1}, )"),
               ContainsSubstring("loop では使えません"));
    CHECK_THAT(errorOf(R"("end": {"mode": "cut", "seconds": 4, "fadeSeconds": 6}, )"),
               ContainsSubstring("曲の長さを超えています"));
    CHECK(warningsFor(scoreWith(R"("end": {"mode": "natural", "seconds": 3}, )")).empty());
    const auto warnings = warningsFor(scoreWith(R"("end": {"mode": "natural", "seconds": 1}, )"));
    REQUIRE(warnings.size() == 1);
    CHECK_THAT(warnings[0], ContainsSubstring("1 個の音は鳴りません"));
}
