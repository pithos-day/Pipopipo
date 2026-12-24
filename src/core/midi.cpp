#include "core/midi.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <tuple>

namespace pipopipo {
namespace {

constexpr double controlStepBeats = 1.0 / 24;
// 音程の滑らかさは耳につきやすいので、CC より細かく刻む
constexpr double bendStepBeats = 1.0 / 192;
constexpr std::uint8_t sustainPedal = 64;

// 折れ線を並べた順に、細かい段に分け、値が変わるところだけを渡す。それぞれの頭と終わりの時刻は必ず守る
template <typename Convert, typename Add>
void sendCurve(const std::vector<Curve>& curves, double stepBeats, Convert convert, Add add) {
    int previous = -1;
    const auto send = [&](const Curve& curve, double beat) {
        const int value = convert(interpolate(curve, beat));
        if (value != previous)
            add(beat, value);
        previous = value;
    };
    // 最初の点より前から鳴る音にも、最初の値を効かせる
    if (!curves.empty())
        send(curves.front(), 0);
    for (const auto& curve : curves) {
        const auto steps = static_cast<int>((curve.back().beat - curve.front().beat) / stepBeats);
        for (int i = 0; i <= steps; ++i)
            send(curve, curve.front().beat + i * stepBeats);
        send(curve, curve.back().beat);
    }
}

} // namespace

std::vector<MidiEvent> toMidiEvents(const Layer& layer, const TempoMap& tempo) {
    // 同じ時刻では、前の音を止める → CC とピッチベンド → 次の音の順に送る
    enum Order { noteOff, control, noteOn };
    struct Pending {
        double beat;
        Order order;
        std::array<std::uint8_t, 3> data;
    };
    const auto byte = [](int value) { return static_cast<std::uint8_t>(value); };

    std::vector<Pending> pending;
    for (const auto& note : layer.notes) {
        pending.push_back({note.start, noteOn, {noteOnStatus, byte(note.pitch), byte(note.velocity)}});
        pending.push_back({note.start + note.length, noteOff, {noteOffStatus, byte(note.pitch), 0}});
    }
    for (const auto& [number, curve] : layer.controls) {
        sendCurve(
            {curve}, controlStepBeats, [](double value) { return static_cast<int>(std::lround(value)); },
            [&, id = byte(number)](double beat, int value) {
                pending.push_back({beat, control, {controlChangeStatus, id, byte(value)}});
            });
    }
    sendCurve(
        layer.bends, bendStepBeats,
        [](double semitones) {
            return std::min(16383,
                            static_cast<int>(std::lround(8192 + semitones / bendRangeSemitones * 8192)));
        },
        [&](double beat, int value) {
            pending.push_back({beat, control, {pitchBendStatus, byte(value & 0x7F), byte(value >> 7)}});
        });
    std::stable_sort(pending.begin(), pending.end(), [](const Pending& a, const Pending& b) {
        return std::tie(a.beat, a.order) < std::tie(b.beat, b.order);
    });

    std::vector<MidiEvent> events;
    events.reserve(pending.size());
    for (const auto& event : pending)
        events.push_back({tempo.secondsAt(event.beat), event.data});
    return events;
}

std::vector<MidiEvent> cutEvents(const std::vector<MidiEvent>& events, double seconds) {
    std::vector<MidiEvent> result;
    std::set<std::uint8_t> sounding;
    bool usesPedal = false;
    for (const auto& event : events) {
        if (event.seconds >= seconds)
            break;
        result.push_back(event);
        const auto kind = event.data[0];
        if (kind == noteOnStatus)
            sounding.insert(event.data[1]);
        else if (kind == noteOffStatus)
            sounding.erase(event.data[1]);
        else if (kind == controlChangeStatus && event.data[1] == sustainPedal)
            usesPedal = true;
    }
    if (usesPedal)
        result.push_back({seconds, {controlChangeStatus, sustainPedal, 0}});
    for (const auto pitch : sounding)
        result.push_back({seconds, {noteOffStatus, pitch, 0}});
    return result;
}

} // namespace pipopipo
