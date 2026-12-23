#include "core/layer.hpp"

#include <algorithm>
#include <limits>
#include <set>
#include <utility>

namespace pipopipo {
namespace {

constexpr std::size_t maxBendLayers = 4;
// 登録してある弦・管・撥弦の音源では、止めてから 0.3 秒で 60 dB 以上下がった
constexpr double releaseSeconds = 0.5;

// 同時に始まり、同じように曲げる音。和音は 1 つの音源で鳴らせる
struct BendGroup {
    std::vector<Note> notes;
    double end = 0; // 拍
};

struct BendLayer {
    std::vector<BendGroup> groups;
};

bool sameBend(const Curve& a, const Curve& b) {
    return std::equal(a.begin(), a.end(), b.begin(), b.end(),
                      [](const auto& x, const auto& y) { return x.beat == y.beat && x.value == y.value; });
}

// 開始拍の順に並べる
std::vector<BendGroup> groupChords(std::vector<Note> notes) {
    std::stable_sort(notes.begin(), notes.end(),
                     [](const Note& a, const Note& b) { return a.start < b.start; });
    std::vector<BendGroup> groups;
    for (const auto& note : notes) {
        const auto chord = std::find_if(groups.rbegin(), groups.rend(), [&](const BendGroup& group) {
            return group.notes.front().start == note.start && sameBend(group.notes.front().bend, note.bend);
        });
        auto& group = chord != groups.rend() ? *chord : groups.emplace_back();
        group.notes.push_back(note);
        group.end = std::max(group.end, note.start + note.length);
    }
    return groups;
}

struct Assignment {
    std::vector<BendLayer> layers;
    std::optional<double> crowdedBeat;
};

Assignment assignBends(const std::vector<Note>& notes, const TempoMap& tempo) {
    Assignment result;
    auto& layers = result.layers;
    const auto endOf = [](const BendLayer& layer) { return layer.groups.back().end; };
    for (const auto& group : groupChords(notes)) {
        const double start = group.notes.front().start;
        const auto quiet = std::find_if(layers.begin(), layers.end(), [&](const BendLayer& layer) {
            return tempo.secondsAt(endOf(layer)) + releaseSeconds <= tempo.secondsAt(start);
        });
        if (quiet != layers.end()) {
            quiet->groups.push_back(group);
        } else if (layers.size() < maxBendLayers) {
            layers.push_back({{group}});
        } else {
            // 余韻が消えた音源がなければ、いちばん前に止めたもの
            const auto oldest =
                std::min_element(layers.begin(), layers.end(),
                                 [&](const BendLayer& a, const BendLayer& b) { return endOf(a) < endOf(b); });
            if (endOf(*oldest) > start + 1e-6 && !result.crowdedBeat)
                result.crowdedBeat = start;
            oldest->groups.push_back(group);
        }
    }
    return result;
}

const std::string& instrumentOf(const Track& track, const Note& note) {
    return note.articulation.empty() ? track.instrument : track.articulations.at(note.articulation);
}

struct NotesByKind {
    std::vector<Note> plain;
    std::vector<Note> bent;
};

// 譜面に書かれた順を保つ。同時に鳴る音を音源に渡す順が変わると、結果が変わるため
std::map<std::string, NotesByKind> notesByInstrument(const Track& track) {
    std::map<std::string, NotesByKind> result;
    for (const auto& note : track.notes) {
        auto& kinds = result[instrumentOf(track, note)];
        (note.bend.empty() ? kinds.plain : kinds.bent).push_back(note);
    }
    return result;
}

Layer makeBendLayer(const Track& track, const std::string& instrument, const BendLayer& source) {
    Layer layer{instrument, {}, track.controls, {}};
    for (std::size_t i = 0; i < source.groups.size(); ++i) {
        const auto& group = source.groups[i];
        layer.notes.insert(layer.notes.end(), group.notes.begin(), group.notes.end());
        const double until = i + 1 < source.groups.size() ? source.groups[i + 1].notes.front().start
                                                          : std::numeric_limits<double>::infinity();
        auto curve = totalBend(track, group.notes.front(), until);
        // 音を止めた後の余韻では、トラックのベンドが動いて範囲を超えることがある
        for (auto& point : curve)
            point.value = std::clamp(point.value, -bendRangeSemitones, bendRangeSemitones);
        layer.bends.push_back(std::move(curve));
    }
    return layer;
}

} // namespace

Curve totalBend(const Track& track, const Note& note, double untilBeat) {
    auto own = note.bend;
    for (auto& point : own)
        point.beat += note.start;
    const auto valueAt = [&](double beat) {
        return (own.empty() ? 0 : interpolate(own, beat)) +
               (track.bend.empty() ? 0 : interpolate(track.bend, beat));
    };
    const auto before = [&](double beat) {
        return (own.empty() ? 0 : valueBefore(own, beat)) +
               (track.bend.empty() ? 0 : valueBefore(track.bend, beat));
    };
    std::set<double> beats;
    for (const auto* curve : {&std::as_const(own), &track.bend})
        for (const auto& point : *curve)
            if (point.beat > note.start && point.beat < untilBeat)
                beats.insert(point.beat);

    Curve total{{note.start, valueAt(note.start)}};
    for (const double beat : beats) {
        const double jumpFrom = before(beat);
        if (jumpFrom != valueAt(beat))
            total.push_back({beat, jumpFrom});
        total.push_back({beat, valueAt(beat)});
    }
    if (untilBeat < std::numeric_limits<double>::infinity())
        total.push_back({untilBeat, before(untilBeat)});
    return total;
}

std::vector<Layer> splitLayers(const Track& track, const TempoMap& tempo) {
    std::vector<Layer> layers;
    for (const auto& [instrument, notes] : notesByInstrument(track)) {
        if (!notes.plain.empty())
            layers.push_back({instrument, notes.plain, track.controls,
                              track.bend.empty() ? std::vector<Curve>{} : std::vector<Curve>{track.bend}});
        for (const auto& bent : assignBends(notes.bent, tempo).layers)
            layers.push_back(makeBendLayer(track, instrument, bent));
    }
    return layers;
}

std::optional<double> findCrowdedBend(const Track& track, const TempoMap& tempo) {
    for (const auto& [instrument, notes] : notesByInstrument(track))
        if (const auto beat = assignBends(notes.bent, tempo).crowdedBeat)
            return beat;
    return std::nullopt;
}

} // namespace pipopipo
