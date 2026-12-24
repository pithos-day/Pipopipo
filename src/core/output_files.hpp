#pragma once

#include <filesystem>
#include <string>

namespace pipopipo {

// render が出力先に書くファイルの名前。check も同じ名前で読む

// トラックと並ぶ WAV の、拡張子を除いた名前。トラックの名前には使えない
inline constexpr const char* mixName = "mix";
inline constexpr const char* reverbName = "reverb";

inline constexpr const char* masterFlacFile = "master.flac";
inline constexpr const char* masterMp3File = "master.mp3";

// name はトラックの名前か、mixName、reverbName
inline std::filesystem::path wavPath(const std::filesystem::path& output, const std::string& name) {
    return output / (name + ".wav");
}

} // namespace pipopipo
