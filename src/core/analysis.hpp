#pragma once

#include <optional>
#include <string>
#include <vector>

#include "core/score.hpp"
#include "core/signal.hpp"

namespace pipopipo {

// 書き出した音での、譜面の 1 音。終わり方に合わせて、時刻を直してある
struct PlayedNote {
    std::string track;
    int pitch = 0;
    double start = 0; // 秒
    double end = 0;
};

// 開始の順。書き出した音に入らない音は含まない
std::vector<PlayedNote> playedNotes(const Score& score);

struct PitchMismatch {
    double seconds = 0;
    int written = 0;
    int heard = 0;
};

struct PitchCheck {
    int tested = 0;
    std::vector<PitchMismatch> mismatches;
    int octaveAbove = 0; // 1 オクターブ上で鳴っている疑いのある音の数
    int octaveBelow = 0;
};

// 1 音だけが鳴っている所で、譜面の音程と、その上下 2 半音のどれがいちばん強いかを比べる。
// notes は 1 つのトラックの音だけを渡す
PitchCheck checkPitches(const StereoSignal& signal, const std::vector<PlayedNote>& notes);

// 波形が周りに比べて急に折れ曲がる時刻 (秒、0.1 秒単位)
std::vector<double> findClicks(const StereoSignal& signal);

// 左の音量から右の音量を引いた差 (dB)
double balanceDb(const StereoSignal& signal);

// 半音 (長 7 度、短 9 度などを含む) で同時に鳴る 2 つの音
struct Clash {
    double start = 0;
    double seconds = 0;
    PlayedNote first;
    PlayedNote second;
};
std::vector<Clash> findClashes(const std::vector<PlayedNote>& notes, double minSeconds);

// くり返したときの、終わりと頭のつながり
struct Seam {
    double step = 0;        // 継ぎ目をまたぐ 1 標本の動き
    double largestNear = 0; // 前後 0.05 秒で、いちばん大きい 1 標本の動き
    double dbBefore = 0;    // 前後 0.5 秒の音量
    double dbAfter = 0;
};
Seam measureSeam(const StereoSignal& signal);

// "C4" の形の音名
std::string pitchName(int pitch);

} // namespace pipopipo
