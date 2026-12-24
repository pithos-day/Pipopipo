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

TEST_CASE("譜面を読み込む") {
    const auto score = parseScore(R"({"tempo": 60, "reverbSeconds": 1.5, "tracks": [
        {"name": "a", "instrument": "strings", "gainDb": -3, "pan": 0.5, "reverb": 0.25,
         "notes": [[0, 1, "C4", 100], [1, 2, 62, 80]], "cc": {"11": [[0, 10], [2, 20]]}}]})");
    REQUIRE(score.tracks.size() == 1);
    const auto& track = score.tracks[0];
    CHECK(track.instrument == "strings");
    CHECK(track.gainDb == -3);
    CHECK(track.pan == 0.5);
    CHECK(track.reverb == 0.25);
    CHECK(score.reverbSeconds == 1.5);
    REQUIRE(track.notes.size() == 2);
    CHECK(track.notes[0].pitch == 60);
    CHECK(track.notes[1].pitch == 62);
    CHECK(track.controls.at(11).size() == 2);
    CHECK_THAT(durationSeconds(score), WithinAbs(6, 1e-9));
}

TEST_CASE("譜面の間違いを場所付きですべて報告する") {
    const auto error = scoreErrorOf(R"({"tempo": 1000, "tracks": [
        {"name": "a", "instrument": "x", "volume": 1, "notes": [[0, 1, "H4", 100], [0, 1, 60], [0, 1, 60, 200]]},
        {"name": "a", "notes": [[0, 2, 60, 100], [1, 1, 60, 100]], "cc": {"mod": [[0, 1]], "1": [[2, 0], [1, 0]]}}]})");
    CHECK_THAT(error, ContainsSubstring("score.tempo: 範囲外"));
    CHECK_THAT(error, ContainsSubstring("tracks[0]: 知らないキーです: volume"));
    CHECK_THAT(error, ContainsSubstring("tracks[0].notes[0][2]: 音名を読めません"));
    CHECK_THAT(error, ContainsSubstring("tracks[0].notes[1]:"));
    CHECK_THAT(error, ContainsSubstring("tracks[0].notes[2][3]: 範囲外"));
    CHECK_THAT(error, ContainsSubstring("tracks[1].instrument:"));
    CHECK_THAT(error, ContainsSubstring("tracks[1].name: トラック名が重複"));
    CHECK_THAT(error, ContainsSubstring("1.0 拍目で前の音と重なって"));
    CHECK_THAT(error, ContainsSubstring("tracks[1].cc.mod:"));
    CHECK_THAT(error, ContainsSubstring("tracks[1].cc.1[1]: 拍が前の点より戻って"));
}

TEST_CASE("音程とベロシティは整数だけを受け付ける") {
    const auto withNote = [](const std::string& note) {
        return R"({"tracks": [{"name": "a", "instrument": "x", "notes": [)" + note + "]}]}";
    };
    CHECK(scoreErrorOf(withNote("[0.5, 1.5, 60.0, 80.0]")).empty());
    const auto error = scoreErrorOf(withNote("[0, 1, 60.7, 80.5]"));
    CHECK_THAT(error, ContainsSubstring("tracks[0].notes[0][2]: 整数ではありません: 60.7"));
    CHECK_THAT(error, ContainsSubstring("tracks[0].notes[0][3]: 整数ではありません: 80.5"));
}

TEST_CASE("JSON でない入力と、ファイル名に使えないトラック名を拒む") {
    CHECK_THAT(scoreErrorOf("{"), ContainsSubstring("JSON として読めません"));
    CHECK_THAT(scoreErrorOf("[]"), ContainsSubstring("オブジェクトではありません"));
    CHECK_THAT(scoreErrorOf(R"({"tracks": [{"name": "../a", "instrument": "x", "notes": [[0, 1, 60, 1]]}]})"),
               ContainsSubstring("ファイル名に使えない"));
}

TEST_CASE("同じ時刻では、ノートオフ、CC、ノートオンの順に送る") {
    Track track;
    track.notes = {{0, 1, 60, 100}, {1, 1, 60, 90}};
    track.controls[1] = {{1, 64}, {1, 65}};
    const auto events = toMidiEvents(splitLayers(track, 120).at(0), 120);
    std::vector<int> atHalfSecond;
    for (const auto& event : events)
        if (event.seconds == 0.5)
            atHalfSecond.push_back(event.data[0]);
    CHECK(atHalfSecond == std::vector<int>{noteOffStatus, controlChangeStatus, noteOnStatus});
}

TEST_CASE("CC を点の間で補間し、端の値を保つ") {
    Track track;
    track.notes = {{0, 8, 60, 100}};
    track.controls[11] = {{2, 0}, {4, 100}};
    std::vector<MidiEvent> controls;
    for (const auto& event : toMidiEvents(splitLayers(track, 60).at(0), 60))
        if (event.data[0] == controlChangeStatus)
            controls.push_back(event);
    REQUIRE(controls.size() > 10);
    CHECK(controls.front().seconds == 0);
    CHECK(controls.front().data[2] == 0);
    CHECK_THAT(controls.back().seconds, WithinAbs(4, 1e-9));
    CHECK(controls.back().data[2] == 100);
    for (const auto& event : controls)
        if (std::abs(event.seconds - 3) < 1e-9)
            CHECK(event.data[2] == 50);
}

TEST_CASE("ピッチベンドを 14 ビットの値にして滑らかに送る") {
    const auto score = parseScore(R"({"tempo": 60, "tracks": [{"name": "a", "instrument": "x",
        "notes": [[0, 4, 60, 100]], "bend": [[1, -2], [2, 0], [3, 2]]}]})");
    std::vector<MidiEvent> bends;
    for (const auto& event : toMidiEvents(splitLayers(score.tracks[0], 60).at(0), 60))
        if (event.data[0] == pitchBendStatus)
            bends.push_back(event);
    const auto valueOf = [](const MidiEvent& event) { return event.data[1] + event.data[2] * 128; };
    REQUIRE(bends.size() > 300);
    CHECK(bends.front().seconds == 0);
    CHECK(valueOf(bends.front()) == 0);
    CHECK(valueOf(bends.back()) == 16383);
    for (std::size_t i = 1; i < bends.size(); ++i)
        CHECK(valueOf(bends[i]) - valueOf(bends[i - 1]) <= 44);
    for (const auto& event : bends)
        if (std::abs(event.seconds - 2) < 1e-9)
            CHECK(valueOf(event) == 8192);

    CHECK_THAT(scoreErrorOf(R"({"tracks": [{"name": "a", "instrument": "x", "notes": [[0, 1, 60, 1]],
        "bend": [[0, 3]]}]})"),
               ContainsSubstring("tracks[0].bend[0][1]: 範囲外"));
}
