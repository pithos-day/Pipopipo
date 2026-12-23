#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace pipopipo {

// SFZ ファイルを読み込んだ状態の、Windows 版 sfizz 用 .vstpreset を作る。
// sfizz は画面からしかファイルを選べないため、保存データを直接組み立てる
std::string makeSfizzPreset(const std::filesystem::path& sfz);

// 書き出すときに、順に読み込ませる音色。sfizz 以外の音色は、そのまま 1 つだけ返す。
// sfizz はサンプルの頭だけを先に読み、残りを裏で読む。書き出しは速いので、裏の読み込みが間に合わず、
// 音が途中で消えることがある (1.2.3 の waitForBackgroundLoading は、受け付けた直後の読み込みを待たない)。
// そこで、先読みの量を先に設定してから SFZ を読み込ませ、サンプルを最初に全部読ませる
std::vector<std::string> presetsForRendering(const std::string& preset);

} // namespace pipopipo
