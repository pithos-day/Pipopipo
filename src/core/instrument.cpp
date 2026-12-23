#include "core/instrument.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <stdexcept>

#include <nlohmann/json.hpp>
#include <unistd.h>

namespace pipopipo {
namespace fs = std::filesystem;
namespace {

void checkName(const std::string& name) {
    if (name.empty() || name.starts_with('.') || name.find('/') != std::string::npos)
        throw std::runtime_error("楽器の名前に使えません: \"" + name + "\"");
}

} // namespace

std::string readFile(const fs::path& path) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream || fs::is_directory(path))
        throw std::runtime_error("読み込めません: " + path.string());
    return {std::istreambuf_iterator<char>(stream), {}};
}

void writeFile(const fs::path& path, const std::string& data) {
    fs::create_directories(path.parent_path());
    auto temporary = path;
    temporary += "." + std::to_string(getpid()) + ".tmp";
    std::ofstream stream(temporary, std::ios::binary);
    stream << data;
    stream.close();
    if (!stream)
        throw std::runtime_error("書き込めません: " + temporary.string());
    fs::rename(temporary, path);
}

InstrumentStore::InstrumentStore(fs::path directoryToUse) : directory(std::move(directoryToUse)) {}

fs::path InstrumentStore::definitionPath(const std::string& name) const {
    checkName(name);
    return directory / (name + ".json");
}

fs::path InstrumentStore::presetPath(const std::string& name) const {
    checkName(name);
    return directory / (name + ".vstpreset");
}

std::vector<Instrument> InstrumentStore::list() const {
    std::vector<Instrument> instruments;
    if (fs::is_directory(directory))
        for (const auto& entry : fs::directory_iterator(directory))
            if (entry.path().extension() == ".json")
                instruments.push_back(load(entry.path().stem()));
    std::sort(instruments.begin(), instruments.end(),
              [](const Instrument& a, const Instrument& b) { return a.name < b.name; });
    return instruments;
}

bool InstrumentStore::contains(const std::string& name) const {
    return fs::exists(definitionPath(name));
}

Instrument InstrumentStore::load(const std::string& name) const {
    if (!contains(name))
        throw std::runtime_error("楽器がありません: " + name +
                                 " (pipopipo instruments で一覧を確認できます)");
    const auto path = definitionPath(name);
    try {
        return {name, nlohmann::json::parse(readFile(path)).at("plugin").get<std::string>()};
    } catch (const nlohmann::json::exception& error) {
        throw std::runtime_error(path.string() + ": " + error.what());
    }
}

void InstrumentStore::save(const Instrument& instrument) const {
    writeFile(definitionPath(instrument.name), nlohmann::json{{"plugin", instrument.plugin}}.dump(2) + "\n");
}

std::string InstrumentStore::readPreset(const std::string& name) const {
    const auto path = presetPath(name);
    return fs::exists(path) ? readFile(path) : std::string();
}

void InstrumentStore::writePreset(const std::string& name, const std::string& data) const {
    writeFile(presetPath(name), data);
}

} // namespace pipopipo
