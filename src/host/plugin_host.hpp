#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>

namespace pipopipo {

inline constexpr double sampleRate = 48000;
// 大きすぎると、内部のバッファが足りずに処理を飛ばす音源がある (sfizz は 1024 まで)
inline constexpr int blockSize = 512;

// VST3 を探して読み込む。メッセージスレッドから使う
class PluginHost {
public:
    explicit PluginHost(std::filesystem::path homeToUse);

    // 走査は遅いので、結果を保存して変わったものだけ調べ直す
    std::vector<juce::PluginDescription> scan();

    // 書き出し用と再生用で、音源の動作モードが変わる
    enum class Mode { offline, realtime };
    std::unique_ptr<juce::AudioPluginInstance> load(const std::string& pluginName, const std::string& preset,
                                                    Mode mode);

private:
    std::filesystem::path home;
    juce::AudioPluginFormatManager formats;
};

std::string readPreset(const juce::AudioPluginInstance& plugin);

// 1 ブロックを処理するのに必要なチャンネル数
int channelsOf(const juce::AudioPluginInstance& plugin);

} // namespace pipopipo
