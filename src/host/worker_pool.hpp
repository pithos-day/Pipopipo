#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace pipopipo {

// 次に受け持つ仕事の番号を返す。残っていなければ空
using NextTask = std::function<std::optional<std::size_t>()>;

// names の仕事を、最大 jobs 個のプロセスで分担する。worker は子プロセスごとに 1 回呼ばれ、
// 空が返るまで仕事を取り続ける。1 つでも失敗したら残りを止め、仕事の名前と理由を例外で伝える。
// スレッドで分けないのは、yabridge の音源を 1 つのプロセスで同時に鳴らすと止まるため。
// fork を使うので、JUCE の初期化など、スレッドを作る処理より前に呼ぶ
void runInProcesses(const std::vector<std::string>& names, int jobs,
                    const std::function<void(const NextTask&)>& worker);

} // namespace pipopipo
