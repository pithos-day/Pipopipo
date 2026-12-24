#pragma once

#include <filesystem>
#include <string>

namespace pipopipo {

std::string readFile(const std::filesystem::path& path);

// 途中で失敗したり、複数のプロセスが同時に書いたりしても、壊れた内容を読ませないよう置き換える
void writeFile(const std::filesystem::path& path, const std::string& data);

} // namespace pipopipo
