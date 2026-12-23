#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "core/layer.hpp"
#include "core/tempo.hpp"

namespace pipopipo {

struct MidiEvent {
    double seconds = 0;
    std::array<std::uint8_t, 3> data{};
};

std::vector<MidiEvent> toMidiEvents(const Layer& layer, const TempoMap& tempo);

// 指定した時刻で鳴っている音をすべて止め、それより後の音を捨てる
std::vector<MidiEvent> cutEvents(const std::vector<MidiEvent>& events, double seconds);

} // namespace pipopipo
