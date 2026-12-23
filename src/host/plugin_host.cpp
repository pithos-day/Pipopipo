#include "host/plugin_host.hpp"

#include <algorithm>
#include <stdexcept>

#include "core/instrument.hpp"
#include "core/sfizz_preset.hpp"

namespace pipopipo {

PluginHost::PluginHost(std::filesystem::path homeToUse) : home(std::move(homeToUse)) {
    juce::addDefaultFormatsToManager(formats);
}

std::vector<juce::PluginDescription> PluginHost::scan() {
    juce::FileSearchPath directories;
    directories.add(juce::File((home / "home/.vst3/yabridge").string()));
    for (const auto* path : {"~/.vst3", "/usr/lib/vst3", "/usr/local/lib/vst3"})
        directories.add(juce::File(path));

    const juce::File cache((home / "plugins.xml").string());
    juce::KnownPluginList known;
    if (const auto xml = juce::parseXML(cache))
        known.recreateFromXml(*xml);

    juce::StringArray files;
    for (auto* format : formats.getFormats()) {
        for (const auto& file : format->searchPathsForPlugins(directories, true, false)) {
            files.add(file);
            juce::OwnedArray<juce::PluginDescription> found;
            known.scanAndAddFile(file, true, found, *format);
        }
    }
    std::vector<juce::PluginDescription> plugins;
    for (const auto& type : known.getTypes()) {
        if (files.contains(type.fileOrIdentifier))
            plugins.push_back(type);
        else
            known.removeType(type);
    }
    const auto xml = known.createXml();
    if (xml == nullptr)
        throw std::runtime_error("音源の一覧を保存できません");
    writeFile(cache.getFullPathName().toStdString(), xml->toString().toStdString());
    std::sort(plugins.begin(), plugins.end(),
              [](const auto& a, const auto& b) { return a.name.compareIgnoreCase(b.name) < 0; });
    return plugins;
}

std::unique_ptr<juce::AudioPluginInstance> PluginHost::load(const std::string& pluginName,
                                                            const std::string& preset, Mode mode) {
    const auto plugins = scan();
    const auto found = std::find_if(plugins.begin(), plugins.end(), [&](const auto& plugin) {
        return plugin.name.toStdString() == pluginName;
    });
    if (found == plugins.end())
        throw std::runtime_error("音源がありません: " + pluginName +
                                 " (pipopipo plugins で一覧を確認できます)");

    juce::String error;
    auto plugin = formats.createPluginInstance(*found, sampleRate, blockSize, error);
    if (plugin == nullptr)
        throw std::runtime_error(pluginName + " を読み込めません: " + error.toStdString());
    plugin->setNonRealtime(mode == Mode::offline);
    plugin->enableAllBuses();
    plugin->prepareToPlay(sampleRate, blockSize);
    if (!preset.empty()) {
        auto* client = plugin->getVST3Client();
        const auto presets = mode == Mode::offline ? presetsForRendering(preset) : std::vector{preset};
        for (const auto& step : presets)
            if (client == nullptr || !client->setPreset({step.data(), step.size()}))
                throw std::runtime_error(pluginName + " に音色を読み込めません");
    }
    return plugin;
}

std::string readPreset(const juce::AudioPluginInstance& plugin) {
    const auto* client = plugin.getVST3Client();
    if (client == nullptr)
        throw std::runtime_error("音色を保存できない音源です");
    const auto preset = client->getPreset();
    if (preset.isEmpty())
        throw std::runtime_error("音源が音色のデータを返しませんでした");
    return {static_cast<const char*>(preset.getData()), preset.getSize()};
}

int channelsOf(const juce::AudioPluginInstance& plugin) {
    return std::max({2, plugin.getTotalNumInputChannels(), plugin.getTotalNumOutputChannels()});
}

} // namespace pipopipo
