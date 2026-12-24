#include <cmath>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "core/layer.hpp"
#include "core/midi.hpp"
#include "core/score_reader.hpp"
#include "score_error.hpp"

using namespace pipopipo;
using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::WithinAbs;

namespace {
std::string jsonWith(const std::string& track) {
    return R"({"tempo": 60, "tracks": [{"name": "a", "instrument": "on", "articulations": {"leg": "leg"}, )" +
           track + "}]}";
}

Score scoreWith(const std::string& track) {
    return parseScore(jsonWith(track));
}

std::string errorOf(const std::string& track) {
    return scoreErrorOf(jsonWith(track));
}

std::vector<Layer> layersOf(const std::string& track) {
    const auto score = scoreWith(track);
    return splitLayers(score.tracks[0], score.tempo);
}

// 指定した時刻に効いているベンド (半音)
double bendAt(const Layer& layer, double seconds) {
    double value = 0;
    for (const auto& event : toMidiEvents(layer, 60))
        if (event.data[0] == pitchBendStatus && event.seconds <= seconds)
            value = (event.data[1] + event.data[2] * 128 - 8192) / 4096.0;
    return value;
}
} // namespace

TEST_CASE("奏法ごとに 1 つの音源に分け、CC とベンドはすべてに送る") {
    const auto layers =
        layersOf(R"("notes": [[4, 1, 62, 80], [0, 1, 60, 80], [1, 1, 64, 80, {"articulation": "leg"}],
        [2, 1, 60, 80], [3, 1, 60, 80, {"articulation": "leg"}], [5, 1, 60, 80, {}]],
        "cc": {"11": [[0, 100]]}, "bend": [[0, 1]])");
    REQUIRE(layers.size() == 2);
    CHECK(layers[0].instrument == "leg");
    CHECK(layers[0].notes.size() == 2);
    CHECK(layers[1].instrument == "on");
    REQUIRE(layers[1].notes.size() == 4);
    // 書かれた順を保つ
    CHECK(layers[1].notes.front().start == 4);
    for (const auto& layer : layers) {
        CHECK(layer.controls.contains(11));
        CHECK_THAT(bendAt(layer, 6), WithinAbs(1, 1e-3));
    }
}

TEST_CASE("音ごとのベンドは、その音だけに効く") {
    const auto layers = layersOf(R"("notes": [[0, 2, 60, 80], [2, 2, 62, 80, {"bend": [[0, -1], [0.5, 0]]}],
        [4, 2, 64, 80, {"bend": [[0, 1.3]]}], [6, 2, 65, 80], [8, 1, 67, 80, {"bend": [[0, -0.5], [1, -0.5]]}]],
        "bend": [[0, 0.25]])");
    // ベンドのない音で 1 つ。4 拍目は 2 拍目の音の余韻があるので分け、8 拍目は最初の音源に戻る
    REQUIRE(layers.size() == 3);
    CHECK(layers[0].notes.size() == 2);
    CHECK_THAT(bendAt(layers[0], 5), WithinAbs(0.25, 1e-3));
    REQUIRE(layers[1].notes.size() == 2);
    CHECK_THAT(bendAt(layers[1], 2), WithinAbs(-0.75, 1e-3));
    CHECK_THAT(bendAt(layers[1], 2.25), WithinAbs(-0.25, 1e-2));
    CHECK_THAT(bendAt(layers[1], 7.99), WithinAbs(0.25, 1e-3));
    CHECK_THAT(bendAt(layers[1], 8), WithinAbs(-0.25, 1e-3));
    CHECK_THAT(bendAt(layers[2], 4), WithinAbs(1.55, 1e-3));

    // 次の音が鳴るより前に、ベンドが済んでいる
    bool bent = false;
    for (const auto& event : toMidiEvents(layers[1], 60)) {
        if (event.data[0] == pitchBendStatus && event.seconds == 8)
            bent = true;
        if (event.data[0] == noteOnStatus && event.data[1] == 67)
            CHECK(bent);
    }
}

TEST_CASE("同じように曲げる和音は分けず、別々に曲げる音は 4 つまで同時に鳴らす") {
    CHECK(layersOf(R"("notes": [[0, 2, 60, 80, {"bend": [[0, -1]]}], [0, 3, 64, 80, {"bend": [[0, -1]]}],
        [0, 2, 67, 80, {"bend": [[0, 1]]}]])")
              .size() == 2);

    const auto notes = [](int count, const std::string& length) {
        std::string text;
        for (int i = 0; i < count; ++i)
            text += (i > 0 ? ", [" : "[") + std::to_string(i) + ", " + length + ", " +
                    std::to_string(60 + i) + R"(, 80, {"bend": [[0, 0.5]]}])";
        return "\"notes\": [" + text + "]";
    };
    CHECK(layersOf(notes(4, "10")).size() == 4);
    CHECK_THAT(errorOf(notes(5, "10")),
               ContainsSubstring("tracks[0].notes: 4.0 拍目で、別々にベンドする音が多すぎます"));
    // 余韻が重なるだけなら、いちばん前に止めた音源を使う
    CHECK(layersOf(notes(12, "0.9")).size() <= 4);
}

TEST_CASE("奏法とベンドの間違いを報告する") {
    CHECK_THAT(errorOf(R"("notes": [[0, 1, 60, 80, {"articulation": "piz"}]])"),
               ContainsSubstring("tracks[0].notes[0][4].articulation: articulations にない奏法です: piz"));
    CHECK_THAT(errorOf(R"("notes": [[0, 1, 60, 80, {"bent": 1}]])"),
               ContainsSubstring("知らないキーです: bent"));
    CHECK_THAT(errorOf(R"("notes": [[0, 1, 60, 80, "leg"]])"),
               ContainsSubstring("オブジェクトではありません"));
    CHECK_THAT(
        errorOf(R"("notes": [[0, 4, 60, 80, {"bend": [[0, 0], [2, 1.5]]}]], "bend": [[0, 0], [4, 1]])"),
        ContainsSubstring("tracks[0].notes[0]: トラックと音のベンドの合計が 4.0 拍目で"));
    CHECK(errorOf(R"("notes": [[0, 4, 60, 80, {"bend": [[0, 2.5]]}]], "bend": [[0, -1]])").empty());
    CHECK_THAT(errorOf(R"("notes": [[0, 2, 60, 80], [1, 1, 60, 80, {"articulation": "leg"}]])"),
               ContainsSubstring("前の音と重なっています"));
}
