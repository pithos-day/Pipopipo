#pragma once

#include "core/score.hpp"
#include "core/signal.hpp"

namespace pipopipo {

// 音色と強弱の幅を整える。フェードをかける前の音に使う。後だと、消えていく音を持ち上げてしまう
void shapeTone(StereoSignal& signal, const Master& master, bool loops);

// 目標の音量に揃え、ピークが上限を超えるところだけを下げる
void matchLoudness(StereoSignal& signal, const Master& master, bool loops);

// 3 秒ごとの音量の、いちばん大きいところと小さいところの差 (dB)。静かすぎるところは数えない
double loudnessRange(const StereoSignal& signal, bool loops);

} // namespace pipopipo
