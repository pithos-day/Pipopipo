#include "core/sfizz_preset.hpp"

#include <array>
#include <bit>
#include <concepts>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <optional>
#include <string_view>
#include <utility>

namespace pipopipo {
namespace {

static_assert(std::endian::native == std::endian::little);

constexpr std::string_view classId = "E8FAB71815ED46E38B5983101E12993F";
constexpr std::int64_t headerSize = 48;
constexpr std::uint64_t stateVersion = 5;
// sfizz の既定
constexpr std::int32_t streamingPreloadFrames = 8192;
// どのサンプルより長い値。sfizz はファイルの長さまでしか読まない
constexpr std::int32_t fullPreloadFrames = 1 << 30;

template <typename T>
    requires std::integral<T> || std::floating_point<T>
void append(std::string& out, T value) {
    const auto bytes = std::bit_cast<std::array<char, sizeof(T)>>(value);
    out.append(bytes.data(), bytes.size());
}

// Steinberg の writeStr8: 終端の NUL を含めた長さ + 本体
void appendText(std::string& out, const std::string& text) {
    append(out, static_cast<std::int32_t>(text.size() + 1));
    out.append(text.c_str(), text.size() + 1);
}

// sfizz-ui 1.2.3 の SfizzVstState::store (version 5) と同じ並び
std::string makeState(const std::string& sfzPath, std::int32_t preloadFrames) {
    std::string state;
    append(state, stateVersion);
    appendText(state, sfzPath);
    append(state, 0.0f);             // 音量 (dB)
    append(state, std::int32_t{64}); // 同時発音数
    append(state, std::int32_t{0});  // オーバーサンプリング
    append(state, preloadFrames);    // 先読みするサンプル数
    appendText(state, "");           // scala ファイル
    append(state, std::int32_t{60}); // scala の基準音
    append(state, 440.0f);           // 基準周波数
    append(state, 0.0f);             // ストレッチチューニング
    append(state, std::int32_t{2});  // 補間の品質 (サンプル / オシレーター)
    append(state, std::int32_t{1});
    append(state, std::int32_t{10}); // 書き出し時の補間の品質
    append(state, std::int32_t{3});
    append(state, std::int16_t{0});  // サステインでリリースを打ち消すか
    append(state, std::int32_t{-1}); // 最後のキースイッチ
    const std::pair<std::uint16_t, float> controls[] = {
        {7, 100.0f / 127}, {10, 0.5f}, {11, 1.0f}, {123, 0.0f}}; // 音量、パン、エクスプレッション、全消音
    append(state, static_cast<std::uint32_t>(std::size(controls)));
    for (const auto& [number, value] : controls) {
        append(state, number);
        append(state, value);
    }
    return state;
}

// .vstpreset: ヘッダー、状態、チャンクの目次
std::string makePreset(const std::string& state) {
    std::string preset = "VST3";
    append(preset, std::int32_t{1});
    preset += classId;
    const auto stateSize = static_cast<std::int64_t>(state.size());
    append(preset, headerSize + stateSize);
    preset += state;
    preset += "List";
    append(preset, std::int32_t{2});
    preset += "Comp";
    append(preset, headerSize);
    append(preset, stateSize);
    preset += "Cont";
    append(preset, headerSize + stateSize);
    append(preset, std::int64_t{0});
    return preset;
}

template <typename T> std::optional<T> readAt(const std::string& data, std::size_t offset) {
    if (offset > data.size() || data.size() - offset < sizeof(T))
        return std::nullopt;
    T value{};
    std::memcpy(&value, data.data() + offset, sizeof(T));
    return value;
}

// makeState の並びで、先読みするサンプル数のある位置。sfizz の画面で保存した音色も同じ並び
std::optional<std::size_t> findPreloadFramesOffset(const std::string& preset) {
    constexpr std::size_t start = headerSize;
    if (preset.size() < start || preset.compare(8, classId.size(), classId) != 0 ||
        readAt<std::uint64_t>(preset, start) != stateVersion)
        return std::nullopt;
    const auto pathSize = readAt<std::int32_t>(preset, start + sizeof(stateVersion));
    if (!pathSize || *pathSize < 0)
        return std::nullopt;
    // パスの後に、音量、同時発音数、オーバーサンプリングが 4 バイトずつ並ぶ
    const auto offset = start + sizeof(stateVersion) + 4 + static_cast<std::size_t>(*pathSize) + 3 * 4;
    return readAt<std::int32_t>(preset, offset) ? std::optional(offset) : std::nullopt;
}

} // namespace

std::string makeSfizzPreset(const std::filesystem::path& sfz) {
    // Wine の Z: ドライブはルートディレクトリを指す
    return makePreset(makeState("Z:" + std::filesystem::canonical(sfz).string(), streamingPreloadFrames));
}

std::vector<std::string> presetsForRendering(const std::string& preset) {
    const auto offset = findPreloadFramesOffset(preset);
    if (!offset)
        return {preset};
    auto full = preset;
    std::memcpy(full.data() + *offset, &fullPreloadFrames, sizeof(fullPreloadFrames));
    return {makePreset(makeState("", fullPreloadFrames)), full};
}

} // namespace pipopipo
