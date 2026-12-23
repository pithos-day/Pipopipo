#pragma once

#include <filesystem>

#include "core/signal.hpp"

namespace pipopipo {

// float32 は 0 dB を超えた波形も保つ。後で足したり下げたりする途中の音に使う
enum class SampleFormat { float32, pcm24 };

void writeWav(const std::filesystem::path& path, const StereoSignal& signal, SampleFormat format);
void writeFlac(const std::filesystem::path& path, const StereoSignal& signal);
// WAV か FLAC を読む
StereoSignal readAudio(const std::filesystem::path& path);

// MP3 は外部の ffmpeg で作る。使えなければ、時間のかかる書き出しの前に例外で知らせる
void requireMp3Encoder();
void writeMp3(const std::filesystem::path& path, const StereoSignal& signal);

} // namespace pipopipo
