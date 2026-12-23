#include <cmath>
#include <numbers>
#include <random>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "core/filter.hpp"
#include "core/loudness.hpp"
#include "core/master.hpp"

using namespace pipopipo;
using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::WithinAbs;

namespace {
std::size_t at(double seconds) {
    return static_cast<std::size_t>(seconds * sampleRate);
}

StereoSignal sine(double seconds, double hz, double levelDb, double phase = 0) {
    StereoSignal signal(at(seconds));
    const double amplitude = std::pow(10, levelDb / 20);
    for (std::size_t i = 0; i < signal.size(); ++i)
        signal.left[i] = signal.right[i] = static_cast<float>(
            amplitude * std::sin(2 * std::numbers::pi * hz * static_cast<double>(i) / sampleRate + phase));
    return signal;
}

double gainAt(const Biquad& filter, double hz) {
    auto signal = sine(2, hz, 0);
    applyFilter(signal, filter, false);
    double sum = 0;
    for (std::size_t i = at(1); i < signal.size(); ++i)
        sum += std::pow(static_cast<double>(signal.left[i]), 2);
    return 10 * std::log10(sum / static_cast<double>(at(1)) * 2);
}

// 静かな部分と大きい部分が交互に来る、強弱のある音
StereoSignal music(double seconds, double quietDb) {
    std::mt19937 random(1);
    std::normal_distribution<float> noise(0, 0.1f);
    StereoSignal signal(at(seconds));
    for (std::size_t i = 0; i < signal.size(); ++i) {
        const double time = static_cast<double>(i) / sampleRate;
        const double section = std::fmod(time, 20) < 10 ? 0 : quietDb;
        const double beat = std::exp(-6 * std::fmod(time, 0.5));
        const auto gain = static_cast<float>(std::pow(10, section / 20) * beat);
        signal.left[i] = gain * noise(random);
        signal.right[i] = gain * noise(random);
    }
    return signal;
}
} // namespace

TEST_CASE("音量を BS.1770 のとおりに測る") {
    // EBU Tech 3341 の試験信号
    CHECK_THAT(integratedLoudness(sine(20, 1000, -23), false), WithinAbs(-23, 0.1));
    CHECK_THAT(integratedLoudness(sine(20, 1000, -33), false), WithinAbs(-33, 0.1));
    auto gated = sine(10, 1000, -36);
    for (const auto& [level, seconds] : {std::pair{-23.0, 60.0}, std::pair{-36.0, 10.0}}) {
        const auto part = sine(seconds, 1000, level);
        gated.left.insert(gated.left.end(), part.left.begin(), part.left.end());
        gated.right.insert(gated.right.end(), part.right.begin(), part.right.end());
    }
    CHECK_THAT(integratedLoudness(gated, false), WithinAbs(-23, 0.1));
    CHECK(integratedLoudness(StereoSignal(at(1)), false) == silentLufs);
}

TEST_CASE("標本の間にあるピークを見つける") {
    // 標本はどれも頂点を外れ、-3 dB にしか見えない
    const auto signal = sine(1, sampleRate / 4, 0, std::numbers::pi / 4);
    CHECK_THAT(20 * std::log10(static_cast<double>(peakOf(signal))), WithinAbs(-3.01, 0.01));
    CHECK_THAT(truePeakDb(signal, true), WithinAbs(0, 0.05));
}

TEST_CASE("ハイパスとピーキングが、指定した周波数に効く") {
    CHECK_THAT(gainAt(highpass(30), 30), WithinAbs(-3, 0.1));
    CHECK(gainAt(highpass(30), 8) < -20);
    CHECK_THAT(gainAt(highpass(30), 1000), WithinAbs(0, 0.01));
    CHECK_THAT(gainAt(peaking(185, -3, 0.75), 185), WithinAbs(-3, 0.05));
    CHECK_THAT(gainAt(peaking(185, -3, 0.75), 5000), WithinAbs(0, 0.05));
}

TEST_CASE("目標の音量に揃え、ピークの上限を守る") {
    for (const bool loops : {false, true}) {
        auto signal = music(30, -6);
        Master master;
        master.lufs = -14;
        master.peakDb = -1.6;
        CHECK(truePeakDb(signal, loops) + master.lufs - integratedLoudness(signal, loops) > 0);
        matchLoudness(signal, master, loops);
        CHECK_THAT(integratedLoudness(signal, loops), WithinAbs(-14, 0.1));
        CHECK(truePeakDb(signal, loops) <= -1.6 + 0.01);
    }
    StereoSignal silence(at(1));
    matchLoudness(silence, Master{}, false);
    CHECK(peakOf(silence) == 0);
}

TEST_CASE("ゆっくりした強弱の幅を縮め、1 音ごとの強弱は残す") {
    const auto original = music(60, -14);
    CHECK_THAT(loudnessRange(original, false), WithinAbs(14, 1));
    auto signal = original;
    Master master;
    master.rangeDb = 6;
    shapeTone(signal, master, false);
    CHECK_THAT(loudnessRange(signal, false), WithinAbs(6, 0.7));
    // 1 拍の中の、鳴り始めと終わりの差
    const auto beatDepth = [](const StereoSignal& audio) {
        const auto level = [&](double from) {
            double sum = 0;
            for (std::size_t i = at(from); i < at(from + 0.05); ++i)
                sum += std::pow(static_cast<double>(audio.left[i]), 2);
            return 10 * std::log10(sum);
        };
        return level(5) - level(5.4);
    };
    CHECK_THAT(beatDepth(signal), WithinAbs(beatDepth(original), 0.2));

    auto narrow = music(60, -3);
    const auto before = narrow.left;
    shapeTone(narrow, master, false);
    CHECK(narrow.left == before);
}

TEST_CASE("くり返す曲は、どこを頭にしても同じ仕上がりになる") {
    Master master;
    master.rangeDb = 5;
    master.highpassHz = 30;
    master.eq = {{185, -3, 0.75}};
    master.lufs = -14;
    const auto finish = [&](StereoSignal signal) {
        shapeTone(signal, master, true);
        matchLoudness(signal, master, true);
        return signal;
    };
    const auto original = music(40, -12);
    // 曲線を測る間隔の倍数だけずらす
    const auto shift = static_cast<std::ptrdiff_t>(at(13));
    auto rotated = original;
    std::rotate(rotated.left.begin(), rotated.left.begin() + shift, rotated.left.end());
    std::rotate(rotated.right.begin(), rotated.right.begin() + shift, rotated.right.end());
    auto expected = finish(original);
    std::rotate(expected.left.begin(), expected.left.begin() + shift, expected.left.end());
    const auto actual = finish(rotated);
    float worst = 0;
    for (std::size_t i = 0; i < actual.size(); ++i)
        worst = std::max(worst, std::abs(actual.left[i] - expected.left[i]));
    CHECK(worst < 1e-3f);
}

TEST_CASE("仕上げの設定を読む") {
    const std::string tracks = R"("tracks": [{"name": "a", "instrument": "x", "notes": [[0, 1, 60, 1]]}]})";
    CHECK_FALSE(parseScore("{" + tracks).master.has_value());
    const auto score =
        parseScore(R"({"end": {"mode": "loop", "seconds": 4}, "master": {"lufs": -18, "peakDb": -1.6,
        "rangeDb": 6, "highpassHz": 30, "eq": [{"hz": 185, "gainDb": -3, "q": 0.75}],
        "formats": ["flac", "mp3"]}, )" +
                   tracks);
    REQUIRE(score.master);
    CHECK(score.master->lufs == -18);
    CHECK(score.master->rangeDb == 6);
    CHECK(score.master->eq.at(0).q == 0.75);
    CHECK((score.master->flac && score.master->mp3));
    REQUIRE(warningsFor(score).size() == 1);
    CHECK_THAT(warningsFor(score)[0], ContainsSubstring("継ぎ目が空きます"));
    try {
        parseScore(R"({"master": {"eq": [{"hz": 5}], "formats": ["wav"], "loud": 1}, )" + tracks);
        FAIL();
    } catch (const ScoreError& error) {
        CHECK_THAT(error.what(), ContainsSubstring("master: 知らないキーです: loud") &&
                                     ContainsSubstring("master.eq[0].gainDb: 数値が必要") &&
                                     ContainsSubstring("master.eq[0].hz: 範囲外") &&
                                     ContainsSubstring("master.formats:"));
    }
}
