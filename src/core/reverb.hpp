#pragma once

#include <vector>

namespace pipopipo {

// 入力と同じ長さの残響だけを返す。元の音は含まない。
// 左右を無相関のノイズで鳴らし続けたとき、残響の音量が入力とほぼ同じになるよう揃えてある
struct StereoSignal {
    std::vector<float> left;
    std::vector<float> right;
};

// decaySeconds は、低い音の残響が 60 dB 下がるまでの時間。高い音はそれより早く消える
StereoSignal reverberate(const StereoSignal& input, double sampleRate, double decaySeconds);

} // namespace pipopipo
