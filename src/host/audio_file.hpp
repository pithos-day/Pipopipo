#pragma once

#include <filesystem>

#include "core/signal.hpp"

namespace pipopipo {

// float32 は 0 dB を超えた波形も保つ。後で足したり下げたりする途中の音に使う
enum class SampleFormat { float32, pcm24 };

void writeWav(const std::filesystem::path& path, const StereoSignal& signal, SampleFormat format);
StereoSignal readWav(const std::filesystem::path& path);

} // namespace pipopipo
