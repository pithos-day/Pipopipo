#pragma once

#include <string>
#include <string_view>

namespace pipopipo {

// "C4" "F#3" "Bb5" を MIDI ノート番号 (C4 = 60) にする。読めなければ -1
int parsePitch(std::string_view name);

// MIDI ノート番号を "C4" の形の音名にする
std::string pitchName(int pitch);

} // namespace pipopipo
