#include <cstdio>
#include <exception>
#include <filesystem>
#include <functional>

#include <CLI/CLI.hpp>
#include <juce_events/juce_events.h>

#include "core/file.hpp"
#include "core/instrument.hpp"
#include "core/pitch.hpp"
#include "core/score.hpp"
#include "core/score_reader.hpp"
#include "core/sfizz_preset.hpp"
#include "host/checker.hpp"
#include "host/editor.hpp"
#include "host/environment.hpp"
#include "host/plugin_host.hpp"
#include "host/renderer.hpp"

using namespace pipopipo;

namespace {

template <typename Action> void withHost(const std::filesystem::path& home, Action action) {
    const juce::ScopedJuceInitialiser_GUI juce;
    PluginHost host(home);
    action(host);
}

void requireNew(const InstrumentStore& instruments, const std::string& name) {
    if (instruments.contains(name))
        throw std::runtime_error("同じ名前の楽器があります: " + name);
}

void listPlugins(PluginHost& host) {
    for (const auto& plugin : host.scan())
        std::printf("%s\t%s\t%s\n", plugin.name.toRawUTF8(), plugin.isInstrument ? "音源" : "エフェクト",
                    plugin.manufacturerName.toRawUTF8());
}

void addInstrument(PluginHost& host, const InstrumentStore& instruments, const Instrument& instrument) {
    requireNew(instruments, instrument.name);
    // 読み込めない音源を登録しないよう確かめ、初期音色も保存しておく
    const auto plugin = host.load(instrument.plugin, {}, PluginHost::Mode::offline);
    instruments.writePreset(instrument.name, readPreset(*plugin));
    instruments.save(instrument);
}

void addSfz(const InstrumentStore& instruments, const std::string& name, const std::string& sfz) {
    requireNew(instruments, name);
    instruments.writePreset(name, makeSfizzPreset(sfz));
    instruments.save({name, "sfizz"});
}

void editInstrument(PluginHost& host, const InstrumentStore& instruments, const std::string& name,
                    const std::vector<std::string>& phrase) {
    std::vector<int> pitches;
    for (const auto& note : phrase) {
        pitches.push_back(parsePitch(note));
        if (pitches.back() < 0)
            throw std::runtime_error("音名を読めません: " + note);
    }
    const auto instrument = instruments.load(name);
    const auto plugin =
        host.load(instrument.plugin, instruments.readPreset(name), PluginHost::Mode::realtime);
    if (const auto preset = editSound(*plugin, name + " - " + instrument.plugin, pitches)) {
        instruments.writePreset(name, *preset);
        std::printf("保存しました: %s\n", name.c_str());
    } else {
        std::printf("保存せずに閉じました: %s\n", name.c_str());
    }
}

} // namespace

int main(int argc, char** argv) {
    CLI::App app{"AI が書いた譜面を VST 音源で鳴らすヘッドレス DAW"};
    app.set_version_flag("--version", PIPOPIPO_VERSION);
    app.require_subcommand(1);

    std::string name, plugin, file, output = "out";
    int jobs = 4;
    std::function<void(const std::filesystem::path& home, const InstrumentStore&)> run;

    app.add_subcommand("plugins", "使える VST3 を一覧にする")->callback([&] {
        run = [](const auto& home, const auto&) {
            withHost(home, [](PluginHost& host) { listPlugins(host); });
        };
    });
    app.add_subcommand("instruments", "登録した楽器を一覧にする")->callback([&] {
        run = [](const auto&, const auto& instruments) {
            for (const auto& instrument : instruments.list())
                std::printf("%s\t%s\n", instrument.name.c_str(), instrument.plugin.c_str());
        };
    });

    auto* add = app.add_subcommand("add", "音源を楽器として登録する");
    add->add_option("name", name, "譜面から参照する名前")->required();
    add->add_option("plugin", plugin, "plugins に出る音源の名前")->required();
    add->callback([&] {
        run = [&](const auto& home, const auto& instruments) {
            withHost(home, [&](PluginHost& host) { addInstrument(host, instruments, {name, plugin}); });
        };
    });

    auto* sfz = app.add_subcommand("add-sfz", "SFZ ファイルを sfizz で鳴らす楽器として登録する");
    sfz->add_option("name", name, "譜面から参照する名前")->required();
    sfz->add_option("file", file, "SFZ ファイル")->required()->check(CLI::ExistingFile);
    sfz->callback(
        [&] { run = [&](const auto&, const auto& instruments) { addSfz(instruments, name, file); }; });

    std::vector<std::string> phrase{"C4", "E4", "G4", "C5"};
    auto* edit = app.add_subcommand("edit", "音源の画面を開き、試奏しながら音色を選んで保存する");
    edit->add_option("name", name, "登録した楽器の名前")->required();
    edit->add_option("--phrase", phrase, "試奏で繰り返す音 (例: --phrase C3 G3 C4)")->capture_default_str();
    edit->callback([&] {
        run = [&](const auto& home, const auto& instruments) {
            withHost(home, [&](PluginHost& host) { editInstrument(host, instruments, name, phrase); });
        };
    });

    auto* render = app.add_subcommand("render", "譜面 (JSON) を WAV に書き出す");
    render->add_option("score", file, "譜面")->required()->check(CLI::ExistingFile);
    render->add_option("-o,--output", output, "出力先のディレクトリ")->capture_default_str();
    render
        ->add_option("-j,--jobs", jobs, "同時に書き出すトラックの数。増やすと速いが、音源のぶんメモリを使う")
        ->check(CLI::Range(1, 64))
        ->capture_default_str();
    render->callback([&] {
        run = [&](const auto& home, const auto& instruments) {
            const auto score = parseScore(readFile(file));
            for (const auto& section : score.tempo.sections())
                std::printf("%s\n", describe(section).c_str());
            for (const auto& warning : warningsFor(score))
                std::fprintf(stderr, "警告: %s\n", warning.c_str());
            renderScore(score, instruments, home, output, jobs);
        };
    });

    CheckOptions checks;
    auto* check = app.add_subcommand("check", "書き出した音を調べ、音量、ノイズ、音程などを表示する");
    check->add_option("score", file, "書き出した譜面")->required()->check(CLI::ExistingFile);
    check->add_option("output", output, "render の出力先のディレクトリ")
        ->required()
        ->check(CLI::ExistingDirectory);
    check
        ->add_option("--at", checks.sectionStarts,
                     "部分ごとの音量を出すときの、部分の頭の秒 (例: --at 0,44,89)")
        ->delimiter(',');
    check->add_option("--clash", checks.clashSeconds, "半音でぶつかる音のうち、挙げるものの最短の秒数")
        ->check(CLI::Range(0.01, 60.0))
        ->capture_default_str();
    check->callback([&] {
        run = [&](const auto&, const auto&) { checkRender(parseScore(readFile(file)), output, checks); };
    });

    CLI11_PARSE(app, argc, argv);

    try {
        const auto home = homeDirectory();
        prepareEnvironment(home);
        run(home, InstrumentStore(home / "instruments"));
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
