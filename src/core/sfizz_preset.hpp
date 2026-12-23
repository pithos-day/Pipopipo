#pragma once

#include <filesystem>
#include <string>

namespace pipopipo {

// SFZ ファイルを読み込んだ状態の、Windows 版 sfizz 用 .vstpreset を作る。
// sfizz は画面からしかファイルを選べないため、保存データを直接組み立てる
std::string makeSfizzPreset(const std::filesystem::path& sfz);

} // namespace pipopipo
