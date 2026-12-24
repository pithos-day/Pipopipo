#include "host/checker.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <functional>
#include <future>
#include <iterator>
#include <stdexcept>
#include <string>
#include <thread>

#include "core/analysis.hpp"
#include "core/loudness.hpp"
#include "core/output_files.hpp"
#include "core/pitch.hpp"
#include "host/audio_file.hpp"

namespace pipopipo {
namespace {

constexpr double maxPeakDb = -1;
constexpr double maxBalanceDb = 1.5;
constexpr double loudnessToleranceDb = 0.5;
constexpr double expectedMatchRatio = 0.93;
constexpr double suspiciousOctaveRatio = 0.3;
constexpr std::size_t maxListed = 8;

struct Section {
    double start = 0;
    double end = 0;
};

struct TrackResult {
    std::vector<double> loudness; // 全体、部分ごと
    std::vector<double> clicks;
    PitchCheck pitches;
};

const char* mark(bool good) {
    return good ? "" : "  ← 要確認";
}

std::vector<Section> makeSections(std::vector<double> starts, double length) {
    if (starts.empty())
        return {};
    if (starts.front() > 0)
        starts.insert(starts.begin(), 0);
    const bool ascending =
        std::adjacent_find(starts.begin(), starts.end(), std::greater_equal<>()) == starts.end();
    if (!ascending || starts.front() < 0 || starts.back() >= length)
        throw std::runtime_error("--at は、0 以上で曲の長さより短い秒を、小さい順に並べてください");
    std::vector<Section> sections;
    for (std::size_t i = 0; i < starts.size(); ++i)
        sections.push_back({starts[i], i + 1 < starts.size() ? starts[i + 1] : length});
    return sections;
}

StereoSignal cutOut(const StereoSignal& signal, const Section& section) {
    const auto at = [&](double seconds) {
        return static_cast<std::ptrdiff_t>(
            std::min(signal.size(), static_cast<std::size_t>(std::lround(seconds * sampleRate))));
    };
    return {{signal.left.begin() + at(section.start), signal.left.begin() + at(section.end)},
            {signal.right.begin() + at(section.start), signal.right.begin() + at(section.end)}};
}

std::vector<double> measureLoudness(const StereoSignal& signal, const std::vector<Section>& sections,
                                    bool loops) {
    std::vector<double> result{integratedLoudness(signal, loops)};
    for (const auto& section : sections)
        result.push_back(integratedLoudness(cutOut(signal, section), false));
    return result;
}

std::string listTimes(const std::vector<double>& times) {
    std::string text;
    for (std::size_t i = 0; i < std::min(times.size(), maxListed); ++i) {
        std::array<char, 32> buffer{};
        std::snprintf(buffer.data(), buffer.size(), " %.1f", times[i]);
        text += buffer.data();
    }
    if (text.empty())
        return text;
    return " (" + text.substr(1) + (times.size() > maxListed ? " ..." : "") + " 秒)";
}

void printLoudness(const std::string& name, const std::vector<double>& values) {
    for (const double value : values)
        if (value <= silentLufs)
            std::printf("      -");
        else
            std::printf(" %6.1f", value);
    std::printf("  %s\n", name.c_str());
}

// finished は、song が仕上げた後の音かどうか。仕上げる前の音には、音量とピークの目標がない
void printSong(const Score& score, const std::string& name, bool finished, const StereoSignal& song,
               double loudness) {
    const double peak = truePeakDb(song, score.loops());
    const double balance = balanceDb(song);
    const auto clicks = findClicks(song);
    std::printf("%s  %.2f 秒\n", name.c_str(), static_cast<double>(song.size()) / sampleRate);
    std::printf("  音量        %.1f LUFS", loudness);
    if (finished)
        std::printf(" (目標 %.1f)%s", score.master->lufs,
                    mark(std::abs(loudness - score.master->lufs) <= loudnessToleranceDb));
    std::printf("\n  ピーク      %.1f dB%s\n", peak, mark(!finished || peak <= maxPeakDb + 0.05));
    std::printf("  左右の差    %+.1f dB (左 - 右)%s\n", balance, mark(std::abs(balance) <= maxBalanceDb));
    std::printf("  プチノイズの候補  %zu か所%s%s\n", clicks.size(), listTimes(clicks).c_str(),
                mark(clicks.empty()));
    if (score.loops()) {
        const auto seam = measureSeam(song);
        std::printf("  継ぎ目      段差 %.5f、前後の動きの最大 %.5f、前後 0.5 秒の音量 %.1f / %.1f dB%s\n",
                    seam.step, seam.largestNear, seam.dbBefore, seam.dbAfter,
                    mark(seam.step <= seam.largestNear));
    }
}

void printPitches(const std::vector<Track>& tracks, const std::vector<TrackResult>& results) {
    std::size_t tested = 0;
    std::size_t mismatched = 0;
    for (const auto& result : results) {
        tested += static_cast<std::size_t>(result.pitches.tested);
        mismatched += result.pitches.mismatches.size();
    }
    std::printf("\n音程  1 音だけ鳴る所の一致 %zu/%zu\n", tested - mismatched, tested);
    for (std::size_t i = 0; i < tracks.size(); ++i) {
        const auto& check = results[i].pitches;
        const auto* name = tracks[i].name.c_str();
        const auto matched = check.tested - static_cast<int>(check.mismatches.size());
        if (matched < expectedMatchRatio * check.tested) {
            std::printf("  要確認 %s: %d/%d ", name, matched, check.tested);
            for (std::size_t k = 0; k < std::min(check.mismatches.size(), maxListed); ++k) {
                const auto& miss = check.mismatches[k];
                std::printf(" %.1f 秒 %s→%s", miss.seconds, pitchName(miss.written).c_str(),
                            pitchName(miss.heard).c_str());
            }
            std::printf("%s\n", check.mismatches.size() > maxListed ? " ..." : "");
        }
        for (const auto& [count, direction] :
             {std::pair{check.octaveAbove, "上"}, std::pair{check.octaveBelow, "下"}})
            if (count > suspiciousOctaveRatio * check.tested)
                std::printf("  1 オクターブ%sで鳴っている疑い %s: %d/%d\n", direction, name, count,
                            check.tested);
    }
}

// トラックは互いに関係なく調べられる
std::vector<TrackResult> checkTracks(const Score& score, const std::filesystem::path& output,
                                     const std::vector<Section>& sections,
                                     const std::vector<PlayedNote>& notes) {
    std::vector<TrackResult> results(score.tracks.size());
    std::atomic<std::size_t> next = 0;
    const auto work = [&] {
        for (auto i = next.fetch_add(1); i < results.size(); i = next.fetch_add(1)) {
            const auto& name = score.tracks[i].name;
            const auto signal = readAudio(wavPath(output, name));
            std::vector<PlayedNote> own;
            std::copy_if(notes.begin(), notes.end(), std::back_inserter(own),
                         [&](const PlayedNote& note) { return note.track == name; });
            results[i] = {measureLoudness(signal, sections, score.loops()), findClicks(signal),
                          checkPitches(signal, own)};
        }
    };
    std::vector<std::future<void>> workers;
    for (unsigned i = 0; i < std::clamp(std::thread::hardware_concurrency(), 1u, 8u); ++i)
        workers.push_back(std::async(std::launch::async, work));
    for (auto& worker : workers)
        worker.get();
    return results;
}

} // namespace

void checkRender(const Score& score, const std::filesystem::path& output, const CheckOptions& options) {
    // master のない譜面なら、残っている master.flac は前に書き出したもの
    const bool finished =
        score.master && score.master->flac && std::filesystem::exists(output / masterFlacFile);
    const auto path = finished ? output / masterFlacFile : wavPath(output, mixName);
    const auto name = path.filename().string();
    const auto song = readAudio(path);
    const auto sections = makeSections(options.sectionStarts, static_cast<double>(song.size()) / sampleRate);
    const auto notes = playedNotes(score);
    const auto tracks = checkTracks(score, output, sections, notes);
    const auto loudness = measureLoudness(song, sections, score.loops());

    printSong(score, name, finished, song, loudness.front());

    std::printf("\n音量 (LUFS)\n   全体");
    for (const auto& section : sections)
        std::printf(" %4.0fs-", section.start);
    std::printf("\n");
    printLoudness(name, loudness);
    for (std::size_t i = 0; i < tracks.size(); ++i)
        printLoudness(score.tracks[i].name, tracks[i].loudness);

    std::printf("\nトラックごとのプチノイズの候補\n");
    bool clean = true;
    for (std::size_t i = 0; i < tracks.size(); ++i)
        if (const auto& clicks = tracks[i].clicks; !clicks.empty()) {
            std::printf("  %s: %zu か所%s\n", score.tracks[i].name.c_str(), clicks.size(),
                        listTimes(clicks).c_str());
            clean = false;
        }
    if (clean)
        std::printf("  なし\n");

    printPitches(score.tracks, tracks);

    const auto clashes = findClashes(notes, options.clashSeconds);
    std::printf("\n半音で %g 秒以上ぶつかる音  %zu か所\n", options.clashSeconds, clashes.size());
    for (const auto& clash : clashes)
        std::printf("  %6.1f 秒  %s %s と %s %s  %.2f 秒\n", clash.start, clash.first.track.c_str(),
                    pitchName(clash.first.pitch).c_str(), clash.second.track.c_str(),
                    pitchName(clash.second.pitch).c_str(), clash.seconds);
}

} // namespace pipopipo
