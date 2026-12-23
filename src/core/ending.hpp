#pragma once

#include <cstddef>
#include <vector>

#include "core/score.hpp"
#include "core/signal.hpp"

namespace pipopipo {

// 終わり方を付ける前に、音源を鳴らす長さ。loop では、頭に重ねる余韻も含む
std::size_t samplesToPlay(const Score& score);

// 残響は音源より長く続くので、loop では頭に重ねるぶんを余計に計算する
std::size_t samplesToReverberate(const Score& score);

// loop で頭に重ねる余韻が、途中で切れて段差にならないよう、最後だけ消していく
void fadeLoopTail(StereoSignal& signal, const Score& score);

// 曲の長さに揃える。natural と cut は切ってフェードし、loop ははみ出した分を頭に重ねる。
// トラックごとにかけても、足した後にかけても結果は同じ。end がなければ何もしない
void applyEnding(StereoSignal& signal, const Score& score);

// 指定した時刻で鳴っている音をすべて止め、それより後の音を捨てる
std::vector<MidiEvent> cutEvents(const std::vector<MidiEvent>& events, double seconds);

} // namespace pipopipo
