#pragma once

#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "core/curve.hpp"
#include "core/tempo.hpp"

namespace pipopipo {

// MIDI の既定。多くの音源がこの幅で反応する
inline constexpr double bendRangeSemitones = 2;

struct Note {
    double start = 0;              // 拍
    double length = 0;             // 拍
    int pitch = 0;                 // MIDI ノート番号 (C4 = 60)
    int velocity = 0;              // 1-127
    std::string articulation = {}; // 空なら、トラックの instrument で鳴らす
    Curve bend = {};               // この音だけのピッチベンド。拍は音の頭から数える
};

struct Track {
    std::string name;
    std::string instrument;
    std::map<std::string, std::string> articulations; // 奏法の名前と、その楽器
    double gainDb = 0;
    double pan = 0;    // -1 (左) から 1 (右)
    double reverb = 0; // リバーブに送る量。0 (なし) から 1
    std::vector<Note> notes;
    std::map<int, Curve> controls; // CC 番号ごとの折れ線。値は 0-127
    Curve bend;                    // ピッチベンドの折れ線。値は半音
};

struct Ending {
    // natural: 余韻を残して消える / loop: 継ぎ目なくくり返せる / cut: 全部の音をその時刻で切る
    enum class Mode { natural, loop, cut };
    Mode mode = Mode::natural;
    double seconds = 0;       // 曲の長さ。natural と cut は、この後に tailSeconds の余韻が付く
    double fadeSeconds = 0.5; // natural と cut で、余韻の最後にかけるフェード
};

struct EqBand {
    double hz = 0;
    double gainDb = 0;
    double q = 1;
};

struct Master {
    double lufs = -16;
    double peakDb = -1;               // トゥルーピークの上限
    std::optional<double> rangeDb;    // 3 秒ごとの音量の幅の上限。なければ縮めない
    std::optional<double> highpassHz; // なければかけない
    std::vector<EqBand> eq;
    bool flac = true;
    bool mp3 = false;
};

struct Score {
    TempoMap tempo;
    double tailSeconds = 3;       // 最後の音が切れた後に残す余韻
    double reverbSeconds = 2;     // 残響が 60 dB 下がるまでの時間
    std::optional<Ending> end;    // なければ、最後の音に余韻を付けて終わる
    std::optional<Master> master; // なければ master.* を書き出さない
    std::vector<Track> tracks;

    bool loops() const { return end && end->mode == Ending::Mode::loop; }
};

// 見つかった問題を 1 行に 1 つずつ、すべて並べる。AI がまとめて直せるようにするため
class ScoreError : public std::runtime_error {
    using std::runtime_error::runtime_error;
};

Score parseScore(std::string_view json);

// "C4" "F#3" "Bb5" を MIDI ノート番号にする。読めなければ -1
int parsePitch(std::string_view name);

// 音源を鳴らす長さ (秒)。余韻を含む
double durationSeconds(const Score& score);

// sync で区切った区間の長さと伸縮率を、人が読む 1 行にする
std::string describe(const TempoSection& section);

// 書き出しは続けられるが、意図と違うかもしれない点
std::vector<std::string> warningsFor(const Score& score);

} // namespace pipopipo
