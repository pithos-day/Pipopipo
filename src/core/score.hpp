#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace pipopipo {

struct Note {
    double start = 0;  // 拍
    double length = 0; // 拍
    int pitch = 0;     // MIDI ノート番号 (C4 = 60)
    int velocity = 0;  // 1-127
};

struct ControlPoint {
    double beat = 0;
    double value = 0;
};

struct Track {
    std::string name;
    std::string instrument;
    double gainDb = 0;
    double pan = 0;    // -1 (左) から 1 (右)
    double reverb = 0; // リバーブに送る量。0 (なし) から 1
    std::vector<Note> notes;
    std::map<int, std::vector<ControlPoint>> controls; // CC 番号ごとの折れ線。値は 0-127
    std::vector<ControlPoint> bend;                    // ピッチベンドの折れ線。値は半音
};

struct Score {
    double tempo = 120;
    double tailSeconds = 3;   // 最後の音が切れた後に残す余韻
    double reverbSeconds = 2; // 残響が 60 dB 下がるまでの時間
    std::vector<Track> tracks;
};

struct MidiEvent {
    double seconds = 0;
    std::array<std::uint8_t, 3> data{};
};

// 見つかった問題を 1 行に 1 つずつ、すべて並べる。AI がまとめて直せるようにするため
class ScoreError : public std::runtime_error {
    using std::runtime_error::runtime_error;
};

Score parseScore(std::string_view json);

// "C4" "F#3" "Bb5" を MIDI ノート番号にする。読めなければ -1
int parsePitch(std::string_view name);

std::vector<MidiEvent> toMidiEvents(const Track& track, double tempo);

double durationSeconds(const Score& score);

} // namespace pipopipo
