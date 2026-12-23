#include <fstream>

#include <catch2/catch_test_macros.hpp>
#include <unistd.h>

#include "core/instrument.hpp"
#include "core/sfizz_preset.hpp"

using namespace pipopipo;
namespace fs = std::filesystem;

namespace {
struct TemporaryDirectory {
    TemporaryDirectory() {
        auto pattern = (fs::temp_directory_path() / "pipopipo-test-XXXXXX").string();
        REQUIRE(mkdtemp(pattern.data()) != nullptr);
        path = pattern;
    }
    ~TemporaryDirectory() { fs::remove_all(path); }
    fs::path path;
};
} // namespace

TEST_CASE("楽器を保存して読み戻す") {
    const TemporaryDirectory directory;
    const InstrumentStore store(directory.path / "instruments");
    CHECK(store.list().empty());

    store.save({"violins", "sfizz"});
    store.save({"pad", "Surge XT"});
    CHECK(store.readPreset("pad").empty());
    const std::string preset("a\0b", 3);
    store.writePreset("pad", preset);

    const auto instruments = store.list();
    REQUIRE(instruments.size() == 2);
    CHECK(instruments[0].name == "pad");
    CHECK(instruments[0].plugin == "Surge XT");
    CHECK(store.readPreset("pad") == preset);
    CHECK_THROWS(store.load("none"));
    CHECK_THROWS(store.save({"../x", "sfizz"}));
}

TEST_CASE("sfizz のプリセットは、目次が状態の範囲を正しく指す") {
    const TemporaryDirectory directory;
    const auto sfz = directory.path / "a.sfz";
    std::ofstream(sfz) << "<region>\n";
    const auto preset = makeSfizzPreset(sfz);
    const auto int64At = [&](std::size_t offset) {
        std::int64_t value = 0;
        preset.copy(reinterpret_cast<char*>(&value), sizeof value, offset);
        return static_cast<std::size_t>(value);
    };
    const auto listOffset = int64At(40);
    CHECK(preset.substr(0, 4) == "VST3");
    CHECK(preset.substr(listOffset, 4) == "List");
    CHECK(preset.substr(listOffset + 8, 4) == "Comp");
    CHECK(int64At(listOffset + 12) == 48);
    CHECK(int64At(listOffset + 20) == listOffset - 48);
    CHECK(preset.find("Z:" + fs::canonical(sfz).string()) != std::string::npos);
}
