#include "core/score.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace pipopipo {
namespace {

// tempo を手で合わせていれば、これより大きくずれることはまずない
constexpr int maxQuietStretchPercent = 10;

} // namespace

double durationSeconds(const Score& score) {
    if (score.end && !score.loops())
        return score.end->seconds + score.tailSeconds;
    double beats = 0;
    for (const auto& track : score.tracks)
        for (const auto& note : track.notes)
            beats = std::max(beats, note.start + note.length);
    const double lastNote = score.tempo.secondsAt(beats);
    return std::max(lastNote, score.end ? score.end->seconds : 0) + score.tailSeconds;
}

std::string describe(const TempoSection& section) {
    std::array<char, 200> text{};
    std::snprintf(text.data(), text.size(),
                  "%g 拍目から %g 拍目: %.2f 秒 (tempo どおりなら %.2f 秒、%+.1f%%)", section.fromBeat,
                  section.toBeat, section.seconds, section.seconds / section.stretch,
                  (section.stretch - 1) * 100);
    return text.data();
}

std::vector<std::string> warningsFor(const Score& score) {
    std::vector<std::string> warnings;
    for (const auto& section : score.tempo.sections())
        if (std::abs(section.stretch - 1) > maxQuietStretchPercent / 100.0 + 1e-9)
            warnings.push_back("sync: " + describe(section) + "。" + std::to_string(maxQuietStretchPercent) +
                               "% を超えて伸縮しています。拍の数え間違いがないか確認してください");
    if (score.end && score.end->mode == Ending::Mode::natural) {
        const double end = durationSeconds(score);
        for (const auto& track : score.tracks) {
            const auto lost = std::count_if(track.notes.begin(), track.notes.end(), [&](const Note& note) {
                return score.tempo.secondsAt(note.start) >= end;
            });
            if (lost > 0)
                warnings.push_back(track.name + ": 曲の終わりより後に始まる " + std::to_string(lost) +
                                   " 個の音は鳴りません");
        }
    }
    if (score.loops() && score.master && score.master->mp3)
        warnings.push_back("master.mp3: MP3 は前後に無音が付くので、くり返すと継ぎ目が空きます。"
                           "くり返して使うには master.flac を使ってください");
    return warnings;
}

} // namespace pipopipo
