#pragma once

#include <filesystem>
#include <vector>

#include "core/score.hpp"

namespace pipopipo {

struct CheckOptions {
    std::vector<double> sectionStarts; // 部分ごとに音量を出すときの、それぞれの頭の秒
    double clashSeconds = 0.4;         // この秒数以上、半音で重なる音を挙げる
};

// 書き出した音を譜面と照らし合わせ、気になるところを表示する。良し悪しは人か AI が決める
void checkRender(const Score& score, const std::filesystem::path& output, const CheckOptions& options);

} // namespace pipopipo
