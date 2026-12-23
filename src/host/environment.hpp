#pragma once

#include <filesystem>

namespace pipopipo {

// $PIPOPIPO_HOME (既定 ~/.local/share/pipopipo)。scripts/env.sh と同じ規則
std::filesystem::path homeDirectory();

// yabridge が専用の Wine prefix を、試奏が PipeWire を使うよう環境変数を設定する。
// ~/.wine を触らないよう、プラグインを読み込む前に必ず呼ぶ
void prepareEnvironment(const std::filesystem::path& home);

} // namespace pipopipo
