#include "core/tempo.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace pipopipo {
namespace {

// 拍の数 beats の間に、テンポが from から to へまっすぐ変わるときの秒数
double rampSeconds(double beats, double from, double to) {
    const double change = (to - from) / from;
    const double constant = beats * 60 / from;
    return std::abs(change) < 1e-9 ? constant : constant * std::log1p(change) / change;
}

// 値が飛ぶ拍では、飛ぶ前の値を返す
double valueBefore(const Curve& curve, double beat) {
    const auto next =
        std::lower_bound(curve.begin(), curve.end(), beat,
                         [](const ControlPoint& point, double value) { return point.beat < value; });
    if (next == curve.begin() || next == curve.end())
        return interpolate(curve, beat);
    const auto& previous = *(next - 1);
    return std::lerp(previous.value, next->value, (beat - previous.beat) / (next->beat - previous.beat));
}

} // namespace

TempoMap::TempoMap(double beatsPerMinute) : TempoMap(Curve{{0, beatsPerMinute}}, {}) {}

TempoMap::TempoMap(Curve tempoToUse, const std::vector<SyncPoint>& sync) : tempo(std::move(tempoToUse)) {
    double seconds = tempo.front().beat * 60 / tempo.front().value;
    for (std::size_t i = 0; i < tempo.size(); ++i) {
        if (i > 0)
            seconds += rampSeconds(tempo[i].beat - tempo[i - 1].beat, tempo[i - 1].value, tempo[i].value);
        pointSeconds.push_back(seconds);
    }

    SyncPoint previous;
    for (const auto& point : sync) {
        TempoSection section{previous.beat, point.beat, point.seconds - previous.seconds, 1, 0, 0};
        section.stretch = section.seconds / (writtenSecondsAt(point.beat) - writtenSecondsAt(previous.beat));
        auto [slowest, fastest] =
            std::minmax({interpolate(tempo, previous.beat), valueBefore(tempo, point.beat)});
        for (const auto& [beat, value] : tempo)
            if (beat > previous.beat && beat < point.beat) {
                slowest = std::min(slowest, value);
                fastest = std::max(fastest, value);
            }
        section.slowest = slowest / section.stretch;
        section.fastest = fastest / section.stretch;
        stretched.push_back(section);
        previous = point;
    }
}

double TempoMap::writtenSecondsAt(double beat) const {
    const auto next =
        std::upper_bound(tempo.begin(), tempo.end(), beat,
                         [](double value, const ControlPoint& point) { return value < point.beat; });
    if (next == tempo.begin())
        return beat * 60 / tempo.front().value;
    const auto index = static_cast<std::size_t>(next - tempo.begin()) - 1;
    const auto& previous = tempo[index];
    return pointSeconds[index] + rampSeconds(beat - previous.beat, previous.value, interpolate(tempo, beat));
}

double TempoMap::secondsAt(double beat) const {
    double start = 0;
    for (const auto& section : stretched) {
        if (beat < section.toBeat)
            return start + (writtenSecondsAt(beat) - writtenSecondsAt(section.fromBeat)) * section.stretch;
        start += section.seconds;
    }
    const double from = stretched.empty() ? 0 : stretched.back().toBeat;
    return start + (writtenSecondsAt(beat) - writtenSecondsAt(from));
}

} // namespace pipopipo
