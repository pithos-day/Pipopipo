#include "core/analysis.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <numbers>
#include <set>
#include <tuple>

namespace pipopipo {
namespace {

constexpr std::size_t spectrumSize = 1 << 17;
constexpr double clickRatio = 25;
constexpr std::size_t clickWindow = 2400;

// 端数は切り捨てる。負の秒は 0 とみなす
std::size_t floorToSamples(double seconds) {
    return static_cast<std::size_t>(std::max(0.0, seconds) * sampleRate);
}

std::vector<float> toMono(const StereoSignal& signal) {
    std::vector<float> mono(signal.size());
    for (std::size_t i = 0; i < mono.size(); ++i)
        mono[i] = (signal.left[i] + signal.right[i]) / 2;
    return mono;
}

double levelDb(const float* samples, std::size_t count) {
    double sum = 0;
    for (std::size_t i = 0; i < count; ++i)
        sum += static_cast<double>(samples[i]) * static_cast<double>(samples[i]);
    return 10 * std::log10(sum / static_cast<double>(std::max<std::size_t>(1, count)) + 1e-18);
}

using Complex = std::complex<float>;

std::vector<Complex> makeTwiddles() {
    std::vector<Complex> twiddles(spectrumSize / 2);
    for (std::size_t i = 0; i < twiddles.size(); ++i) {
        const double angle =
            -2 * std::numbers::pi * static_cast<double>(i) / static_cast<double>(spectrumSize);
        twiddles[i] = {static_cast<float>(std::cos(angle)), static_cast<float>(std::sin(angle))};
    }
    return twiddles;
}

// 長さ spectrumSize の FFT
void transform(std::vector<Complex>& values) {
    static const auto twiddles = makeTwiddles();
    for (std::size_t i = 1, j = 0; i < spectrumSize; ++i) {
        std::size_t bit = spectrumSize >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap(values[i], values[j]);
    }
    for (std::size_t half = 1; half < spectrumSize; half *= 2) {
        const std::size_t stride = spectrumSize / (2 * half);
        for (std::size_t start = 0; start < spectrumSize; start += 2 * half)
            for (std::size_t k = 0; k < half; ++k) {
                const auto a = values[start + k];
                const auto b = values[start + k + half];
                const auto w = twiddles[k * stride];
                const Complex turned{b.real() * w.real() - b.imag() * w.imag(),
                                     b.real() * w.imag() + b.imag() * w.real()};
                values[start + k] = a + turned;
                values[start + k + half] = a - turned;
            }
    }
}

class Spectrum {
public:
    Spectrum(const float* samples, std::size_t count)
        : values(spectrumSize), window(static_cast<double>(count)) {
        for (std::size_t i = 0; i < count; ++i) {
            const double phase = static_cast<double>(i) / static_cast<double>(count - 1);
            const double weight = 0.5 - 0.5 * std::cos(2 * std::numbers::pi * phase);
            values[i] = samples[i] * static_cast<float>(weight);
        }
        transform(values);
    }

    // 1 オクターブ下の倍音を、音程 pitch の音の裾と見分けられるか。短く低い音では見分けられない
    bool separatesOctaveBelow(int pitch) const { return frequencyOf(pitch) / 2 > 2.5 * sampleRate / window; }

    // 音程 pitch の multiple 倍の周波数の、上下 2% での最大
    double at(int pitch, double multiple) const {
        const double hz = frequencyOf(pitch) * multiple;
        const auto bin = [](double frequency) {
            return static_cast<std::size_t>(frequency * static_cast<double>(spectrumSize) / sampleRate);
        };
        float peak = 0;
        for (auto i = bin(hz * 0.98); i <= std::min(bin(hz * 1.02), spectrumSize / 2); ++i)
            peak = std::max(peak, std::abs(values[i]));
        return static_cast<double>(peak);
    }

private:
    static double frequencyOf(int pitch) { return 440 * std::pow(2, (pitch - 69) / 12.0); }

    std::vector<Complex> values;
    double window;
};

int strongestNear(const Spectrum& spectrum, int written) {
    int best = written;
    double strongest = -1;
    for (int pitch = written - 2; pitch <= written + 2; ++pitch) {
        const double strength = spectrum.at(pitch, 1) + spectrum.at(pitch, 2) + spectrum.at(pitch, 3);
        if (strength > strongest) {
            strongest = strength;
            best = pitch;
        }
    }
    return best;
}

// 同時に始まる音や、鳴り続けている前の音があると、どの音を測ったのか分からない
bool soundsAlone(const std::vector<PlayedNote>& notes, std::size_t index) {
    const auto& note = notes[index];
    const auto from = index >= 3 ? index - 3 : 0;
    const auto to = std::min(notes.size(), index + 4);
    for (auto i = from; i < to; ++i)
        if (i != index && std::abs(notes[i].start - note.start) < 0.03)
            return false;
    return index == 0 || notes[index - 1].end <= note.start + 0.05;
}

} // namespace

std::vector<PlayedNote> playedNotes(const Score& score) {
    const double length = durationSeconds(score);
    std::vector<PlayedNote> result;
    for (const auto& track : score.tracks)
        for (const auto& note : track.notes) {
            PlayedNote played{track.name, note.pitch, score.tempo.secondsAt(note.start),
                              score.tempo.secondsAt(note.start + note.length)};
            if (score.loops()) {
                const double loopOffsetSeconds =
                    std::floor(played.start / score.end->seconds) * score.end->seconds;
                played.start -= loopOffsetSeconds;
                played.end -= loopOffsetSeconds;
            } else if (score.end) {
                const bool cuts = score.end->mode == Ending::Mode::cut;
                if (played.start >= (cuts ? score.end->seconds : length))
                    continue;
                played.end = std::min(played.end, cuts ? score.end->seconds : length);
            }
            result.push_back(played);
        }
    std::stable_sort(result.begin(), result.end(), [](const PlayedNote& a, const PlayedNote& b) {
        return std::tie(a.start, a.end, a.pitch) < std::tie(b.start, b.end, b.pitch);
    });
    return result;
}

PitchCheck checkPitches(const StereoSignal& signal, const std::vector<PlayedNote>& notes) {
    const auto mono = toMono(signal);
    PitchCheck result;
    for (std::size_t i = 0; i < notes.size(); ++i) {
        const auto& note = notes[i];
        if (!soundsAlone(notes, i))
            continue;
        // 鳴り始めの雑音を避けて測る
        const auto start = floorToSamples(note.start + 0.06);
        const double seconds = std::clamp(note.end - note.start - 0.06, 0.08, 0.25);
        if (start >= mono.size())
            continue;
        const auto count = std::min(floorToSamples(seconds), mono.size() - start);
        const float* samples = mono.data() + start;
        if (count < 3000 ||
            std::none_of(samples, samples + count, [](float value) { return std::abs(value) >= 1e-4f; }))
            continue;
        const Spectrum spectrum(samples, count);
        ++result.tested;
        if (const int heard = strongestNear(spectrum, note.pitch); heard != note.pitch)
            result.mismatches.push_back({note.start, note.pitch, heard});
        const double fundamental = spectrum.at(note.pitch, 1);
        const double second = spectrum.at(note.pitch, 2);
        if (fundamental < second * 0.02)
            ++result.octaveAbove;
        // 1 オクターブ下の音なら、譜面の音の 0.5 倍と 1.5 倍にも、はっきりした倍音がある。
        // 低い弦は基音が弱いので、基音ではなく、いちばん強い倍音と比べる
        const double strongest = std::max({fundamental, second, spectrum.at(note.pitch, 3)});
        const double between = std::min(spectrum.at(note.pitch, 0.5), spectrum.at(note.pitch, 1.5));
        if (spectrum.separatesOctaveBelow(note.pitch) && between > strongest * 0.3)
            ++result.octaveBelow;
    }
    return result;
}

std::vector<double> findClicks(const StereoSignal& signal) {
    const auto mono = toMono(signal);
    if (mono.size() < 3)
        return {};
    std::vector<double> total(mono.size() - 1);
    const auto curvatureAt = [&](std::size_t i) {
        return static_cast<double>(mono[i + 2]) - 2 * static_cast<double>(mono[i + 1]) +
               static_cast<double>(mono[i]);
    };
    const auto count = mono.size() - 2;
    for (std::size_t i = 0; i < count; ++i)
        total[i + 1] = total[i] + curvatureAt(i) * curvatureAt(i);
    std::set<long> tenths;
    for (std::size_t i = 0; i < count; ++i) {
        const auto from = i > clickWindow / 2 ? i - clickWindow / 2 : 0;
        const auto to = std::min(count, i + clickWindow / 2);
        const double around = std::sqrt((total[to] - total[from]) / clickWindow) + 1e-5;
        if (std::abs(curvatureAt(i)) > clickRatio * around)
            tenths.insert(std::lround(static_cast<double>(i) / sampleRate * 10));
    }
    std::vector<double> times;
    for (const long tenth : tenths)
        times.push_back(static_cast<double>(tenth) / 10);
    return times;
}

double balanceDb(const StereoSignal& signal) {
    return levelDb(signal.left.data(), signal.size()) - levelDb(signal.right.data(), signal.size());
}

std::vector<Clash> findClashes(const std::vector<PlayedNote>& notes, double minSeconds) {
    std::vector<Clash> clashes;
    for (std::size_t i = 0; i < notes.size(); ++i)
        for (std::size_t k = i + 1; k < notes.size() && notes[k].start < notes[i].end; ++k) {
            const double seconds = std::min(notes[i].end, notes[k].end) - notes[k].start;
            const int interval = std::abs(notes[i].pitch - notes[k].pitch) % 12;
            if (seconds >= minSeconds && (interval == 1 || interval == 11))
                clashes.push_back({notes[k].start, seconds, notes[i], notes[k]});
        }
    std::stable_sort(clashes.begin(), clashes.end(),
                     [](const Clash& a, const Clash& b) { return a.start < b.start; });
    return clashes;
}

Seam measureSeam(const StereoSignal& signal) {
    const auto mono = toMono(signal);
    const auto size = mono.size();
    Seam seam;
    if (size < 2)
        return seam;
    const auto move = [&](std::size_t from) {
        return std::abs(static_cast<double>(mono[(from + 1) % size]) -
                        static_cast<double>(mono[from % size]));
    };
    seam.step = move(size - 1);
    const auto near = std::min(floorToSamples(0.05), size / 2);
    for (std::size_t i = 1; i < near; ++i)
        seam.largestNear = std::max({seam.largestNear, move(size - 1 - i), move(size - 1 + i)});
    const auto half = std::min(floorToSamples(0.5), size);
    seam.dbBefore = levelDb(mono.data() + size - half, half);
    seam.dbAfter = levelDb(mono.data(), half);
    return seam;
}

std::string pitchName(int pitch) {
    constexpr std::array names{"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return names[static_cast<std::size_t>(pitch % 12)] + std::to_string(pitch / 12 - 1);
}

} // namespace pipopipo
