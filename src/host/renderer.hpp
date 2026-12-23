#pragma once

#include <filesystem>

#include "core/instrument.hpp"
#include "core/score.hpp"
#include "host/plugin_host.hpp"

namespace pipopipo {

// トラックごとの WAV、残響だけの reverb.wav、それらを足して音量を揃えた mix.wav を書き出す
void renderScore(const Score& score, const InstrumentStore& instruments, PluginHost& host,
                 const std::filesystem::path& output);

} // namespace pipopipo
