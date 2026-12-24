#include <cmath>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "core/layer.hpp"
#include "core/midi.hpp"
#include "core/score.hpp"
#include "core/score_reader.hpp"
#include "score_error.hpp"

using namespace pipopipo;
using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::WithinAbs;

namespace {
std::string jsonWith(const std::string& tempo) {
    return "{" + tempo + R"("tracks": [{"name": "a", "instrument": "x", "notes": [[8, 4, 60, 100]],
        "cc": {"11": [[8, 100]]}, "bend": [[8, 1], [12, 0]]}]})";
}

Score scoreWith(const std::string& tempo) {
    return parseScore(jsonWith(tempo));
}

std::string errorOf(const std::string& tempo) {
    return scoreErrorOf(jsonWith(tempo));
}
} // namespace

TEST_CASE("テンポが一定なら、拍と秒は比例する") {
    CHECK(TempoMap(90).secondsAt(3) == 2);
    CHECK(TempoMap(90).sections().empty());
    CHECK_THAT(durationSeconds(scoreWith(R"("tempo": 60, "tailSeconds": 1, )")), WithinAbs(13, 1e-9));
}

TEST_CASE("テンポを段階的に、またはなめらかに変える") {
    // 4 拍目で 60 から 120 に飛ぶ
    const TempoMap steps({{0, 60}, {4, 60}, {4, 120}}, {});
    CHECK_THAT(steps.secondsAt(4), WithinAbs(4, 1e-9));
    CHECK_THAT(steps.secondsAt(8), WithinAbs(6, 1e-9));

    const TempoMap ramp({{2, 60}, {6, 120}}, {});
    CHECK_THAT(ramp.secondsAt(2), WithinAbs(2, 1e-9));
    // 細かく足し合わせた値と比べる
    double sum = 2;
    for (int i = 0; i < 40000; ++i)
        sum += 60 / (60 + 60 * (i + 0.5) / 40000) * 4 / 40000;
    CHECK_THAT(ramp.secondsAt(6), WithinAbs(sum, 1e-6));
    CHECK_THAT(ramp.secondsAt(8), WithinAbs(sum + 1, 1e-6));
}

TEST_CASE("sync は区間を伸縮して秒に合わせ、最後の点より後は伸縮しない") {
    const TempoMap map({{0, 60}, {8, 120}, {16, 60}}, {{8, 5}, {12, 8}});
    CHECK(map.secondsAt(0) == 0);
    CHECK_THAT(map.secondsAt(8), WithinAbs(5, 1e-9));
    CHECK_THAT(map.secondsAt(12), WithinAbs(8, 1e-9));
    const TempoMap written({{0, 60}, {8, 120}, {16, 60}}, {});
    CHECK_THAT(map.secondsAt(20) - map.secondsAt(12),
               WithinAbs(written.secondsAt(20) - written.secondsAt(12), 1e-9));
    // 区間の中では、tempo の揺れの形を保つ
    CHECK_THAT(map.secondsAt(4) / 5, WithinAbs(written.secondsAt(4) / written.secondsAt(8), 1e-9));
    for (double beat = 0.1; beat < 20; beat += 0.1)
        CHECK(map.secondsAt(beat) > map.secondsAt(beat - 0.1));
    REQUIRE(map.sections().size() == 2);
    CHECK_THAT(map.sections()[1].stretch,
               WithinAbs(3 / (written.secondsAt(12) - written.secondsAt(8)), 1e-9));
}

TEST_CASE("音、CC、ベンドが同じテンポの変化に従う") {
    const auto score = scoreWith(R"("tempo": [[0, 60], [4, 120]], "sync": [[8, 6.5], [12, 9]], )");
    double noteOn = 0, noteOff = 0, lastBend = 0;
    for (const auto& event : toMidiEvents(splitLayers(score.tracks[0], score.tempo).at(0), score.tempo)) {
        if (event.data[0] == noteOnStatus)
            noteOn = event.seconds;
        else if (event.data[0] == noteOffStatus)
            noteOff = event.seconds;
        else if (event.data[0] == pitchBendStatus)
            lastBend = event.seconds;
    }
    CHECK_THAT(noteOn, WithinAbs(6.5, 1e-9));
    CHECK_THAT(noteOff, WithinAbs(9, 1e-9));
    CHECK_THAT(lastBend, WithinAbs(9, 0.02));
    CHECK_THAT(durationSeconds(score), WithinAbs(12, 1e-9));
}

TEST_CASE("sync の間違いを報告し、大きな伸縮を警告する") {
    CHECK_THAT(errorOf(R"("tempo": [[0, 60], [4, 500]], )"), ContainsSubstring("score.tempo[1][1]: 範囲外"));
    CHECK_THAT(errorOf(R"("sync": [[8, 4], [8, 5]], )"), ContainsSubstring("sync[1]:"));
    CHECK_THAT(errorOf(R"("sync": [[4, 4], [8, 3]], )"), ContainsSubstring("sync[1]:"));
    CHECK_THAT(errorOf(R"("sync": [[0, 1], [8, 5]], )"), ContainsSubstring("sync[0]:"));
    CHECK(errorOf(R"("sync": [[0, 0], [8, 4]], )").empty());
    CHECK_THAT(errorOf(R"("tempo": 60, "sync": [[8, 1]], )"), ContainsSubstring("テンポが範囲外です: 480.0"));

    // 60 で 8 拍は 8 秒。ちょうど 10% までは警告しない
    CHECK(warningsFor(scoreWith(R"("tempo": 60, "sync": [[8, 8.8]], )")).empty());
    const auto warnings = warningsFor(scoreWith(R"("tempo": 60, "sync": [[8, 8.8], [12, 12]], )"));
    REQUIRE(warnings.size() == 1);
    CHECK_THAT(warnings[0],
               ContainsSubstring("8 拍目から 12 拍目: 3.20 秒 (tempo どおりなら 4.00 秒、-20.0%)"));
}
