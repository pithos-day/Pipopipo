#pragma once

#include <filesystem>

#include "core/instrument.hpp"
#include "core/score.hpp"

namespace pipopipo {

// トラックごとの WAV、残響だけの reverb.wav、それらを足して音量を揃えた mix.wav を書き出す。
// トラックは最大 jobs 個のプロセスで同時に書き出す。JUCE を初期化する前に呼ぶ
void renderScore(const Score& score, const InstrumentStore& instruments, const std::filesystem::path& home,
                 const std::filesystem::path& output, int jobs);

} // namespace pipopipo
