#pragma once

#include <optional>
#include <string>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>

namespace pipopipo {

// 音源の画面を開き、試奏を聴きながら音色を選べるようにする。閉じるまで戻らない。
// 保存が選ばれたら音色のデータを、選ばれなければ空を返す
std::optional<std::string> editSound(juce::AudioPluginInstance& plugin, const std::string& title,
                                     const std::vector<int>& phrase);

} // namespace pipopipo
