#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "core/layer.hpp"
#include "core/tempo.hpp"

namespace pipopipo {

// MidiEvent の data の先頭に入る、イベントの種類 (チャンネル 1)
inline constexpr std::uint8_t noteOffStatus = 0x80;
inline constexpr std::uint8_t noteOnStatus = 0x90;
inline constexpr std::uint8_t controlChangeStatus = 0xB0;
inline constexpr std::uint8_t pitchBendStatus = 0xE0;

struct MidiEvent {
    double seconds = 0;
    std::array<std::uint8_t, 3> data{};
};

std::vector<MidiEvent> toMidiEvents(const Layer& layer, const TempoMap& tempo);

// 指定した時刻で鳴っている音をすべて止め、それより後の音を捨てる
std::vector<MidiEvent> cutEvents(const std::vector<MidiEvent>& events, double seconds);

} // namespace pipopipo
