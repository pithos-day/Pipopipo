#include <cmath>
#include <numbers>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "core/analysis.hpp"

using namespace pipopipo;
using Catch::Matchers::WithinAbs;

namespace {
// 倍音を持つ音を、notes の時刻に書き足す。transpose だけ譜面とずらして鳴らす
StereoSignal synthesize(const std::vector<PlayedNote>& notes, int transpose = 0) {
    StereoSignal signal(static_cast<std::size_t>(10 * sampleRate));
    for (const auto& note : notes) {
        const double hz = 440 * std::pow(2, (note.pitch + transpose - 69) / 12.0);
        const auto start = static_cast<std::size_t>(note.start * sampleRate);
        const auto end = static_cast<std::size_t>(note.end * sampleRate);
        for (auto i = start; i < end; ++i) {
            const double time = static_cast<double>(i - start) / sampleRate;
            const double fade = std::min({1.0, time / 0.01, (note.end - note.start - time) / 0.01});
            double value = 0;
            for (int harmonic = 1; harmonic <= 5; ++harmonic)
                value += std::sin(2 * std::numbers::pi * hz * harmonic * time) / harmonic;
            signal.left[i] = signal.right[i] = static_cast<float>(0.1 * fade * value);
        }
    }
    return signal;
}

const std::vector<PlayedNote> melody{{"a", 40, 0, 1}, {"a", 60, 1, 2}, {"a", 63, 2, 2.5}, {"a", 84, 3, 4}};
} // namespace

TEST_CASE("譜面の音程と、鳴っている音程を比べる") {
    const auto good = checkPitches(synthesize(melody), melody);
    CHECK(good.tested == 4);
    CHECK(good.mismatches.empty());
    CHECK(good.octaveAbove == 0);
    CHECK(good.octaveBelow == 0);

    const auto sharp = checkPitches(synthesize(melody, 1), melody);
    REQUIRE(sharp.mismatches.size() == 4);
    CHECK(sharp.mismatches[1].seconds == 1);
    CHECK(sharp.mismatches[1].heard == 61);

    CHECK(checkPitches(synthesize(melody, 12), melody).octaveAbove == 4);
    CHECK(checkPitches(synthesize(melody, -12), melody).octaveBelow == 4);

    // 和音は測らない
    const std::vector<PlayedNote> chord{{"a", 60, 0, 1}, {"a", 64, 0, 1}};
    CHECK(checkPitches(synthesize(chord), chord).tested == 0);
}

TEST_CASE("プチノイズの時刻を見つける") {
    auto signal = synthesize(melody);
    CHECK(findClicks(signal).empty());
    for (std::size_t i = static_cast<std::size_t>(1.5 * sampleRate); i < signal.size(); ++i)
        signal.left[i] += 0.3f;
    CHECK(findClicks(signal) == std::vector<double>{1.5});
}

TEST_CASE("左右の音量の差を測る") {
    auto signal = synthesize(melody);
    for (float& value : signal.right)
        value *= 0.5f;
    CHECK_THAT(balanceDb(signal), WithinAbs(6.02, 0.01));
}

TEST_CASE("半音で長く重なる音だけを挙げる") {
    const std::vector<PlayedNote> notes{
        {"a", 60, 0, 2}, {"b", 73, 0.5, 3}, {"c", 71, 1.8, 2.2}, {"d", 64, 2, 3}};
    const auto clashes = findClashes(notes, 0.4);
    REQUIRE(clashes.size() == 1);
    CHECK(clashes[0].start == 0.5);
    CHECK(clashes[0].seconds == 1.5);
    CHECK(clashes[0].second.track == "b");
    CHECK(findClashes(notes, 0.1).size() == 2);
}

TEST_CASE("MIDI ノート番号を音名にする") {
    CHECK(pitchName(73) == "C#5");
}

TEST_CASE("くり返しの継ぎ目の段差を測る") {
    StereoSignal signal(static_cast<std::size_t>(sampleRate));
    for (std::size_t i = 0; i < signal.size(); ++i)
        signal.left[i] = signal.right[i] = static_cast<float>(
            0.5 * std::sin(2 * std::numbers::pi * 100 * static_cast<double>(i) / sampleRate));
    const auto smooth = measureSeam(signal);
    CHECK(smooth.step <= smooth.largestNear * 1.001);
    CHECK_THAT(smooth.dbBefore, WithinAbs(smooth.dbAfter, 0.01));
    signal.left.resize(signal.size() - 120);
    signal.right.resize(signal.left.size());
    const auto broken = measureSeam(signal);
    CHECK(broken.step > broken.largestNear * 10);
}

TEST_CASE("終わり方に合わせて、鳴る時刻を直す") {
    const auto notesWith = [](const std::string& end) {
        return playedNotes(parseScore(R"({"tempo": 60, "tailSeconds": 1, )" + end +
                                      R"("tracks": [{"name": "a", "instrument": "x",
            "notes": [[0, 1, 60, 100], [3, 3, 62, 100], [5, 1, 64, 100]]}]})"));
    };
    CHECK(notesWith("").size() == 3);
    const auto cut = notesWith(R"("end": {"mode": "cut", "seconds": 4}, )");
    REQUIRE(cut.size() == 2);
    CHECK(cut[1].end == 4);
    CHECK(notesWith(R"("end": {"mode": "natural", "seconds": 4.5}, )").size() == 3);
    const auto loop = notesWith(R"("end": {"mode": "loop", "seconds": 4}, )");
    REQUIRE(loop.size() == 3);
    CHECK(loop[1].pitch == 64);
    CHECK(loop[1].start == 1);
}
