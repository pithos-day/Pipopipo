#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace pipopipo {

// 音源と、そこで選んだ音色の組。譜面からは名前で参照する
struct Instrument {
    std::string name;
    std::string plugin; // VST3 の中のプラグイン名 (例: "Surge XT")
};

// $PIPOPIPO_HOME/instruments に <名前>.json と <名前>.vstpreset を置く
class InstrumentStore {
public:
    explicit InstrumentStore(std::filesystem::path directoryToUse);

    std::vector<Instrument> list() const;
    bool contains(const std::string& name) const;
    Instrument load(const std::string& name) const;
    void save(const Instrument& instrument) const;

    std::filesystem::path presetPath(const std::string& name) const;
    std::string readPreset(const std::string& name) const; // なければ空 (音源の初期状態)
    void writePreset(const std::string& name, const std::string& data) const;

private:
    std::filesystem::path definitionPath(const std::string& name) const;

    std::filesystem::path directory;
};

std::string readFile(const std::filesystem::path& path);

// 途中で失敗したり、複数のプロセスが同時に書いたりしても、壊れた内容を読ませないよう置き換える
void writeFile(const std::filesystem::path& path, const std::string& data);

} // namespace pipopipo
