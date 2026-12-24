#include <catch2/catch_test_macros.hpp>

#include "core/pitch.hpp"

using namespace pipopipo;

TEST_CASE("音名を MIDI ノート番号にする") {
    CHECK(parsePitch("C4") == 60);
    CHECK(parsePitch("F#3") == 54);
    CHECK(parsePitch("Bb5") == 82);
    CHECK(parsePitch("C-1") == 0);
    CHECK(parsePitch("G9") == 127);
    for (const auto* name : {"", "H4", "C", "C#", "c4", "C10", "G#9", "Cb-1", "C4x"}) {
        CAPTURE(name);
        CHECK(parsePitch(name) == -1);
    }
}

TEST_CASE("MIDI ノート番号を音名にする") {
    CHECK(pitchName(73) == "C#5");
}
