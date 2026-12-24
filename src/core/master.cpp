#include "core/master.hpp"

#include <algorithm>
#include <cmath>
#include <deque>
#include <numbers>

#include "core/filter.hpp"
#include "core/loudness.hpp"

namespace pipopipo {
namespace {

constexpr double curveWindowSeconds = 3;
constexpr double curveHopSeconds = 0.1;
// いちばん大きいところよりこれだけ小さいところは、間や余韻とみなして幅に数えない
constexpr double activeDepthDb = 26;
constexpr double loudestPercent = 95; // いちばん大きいところとみなす位置
// 強弱の幅を測る端。わずかな区間に左右されないよう、最大と最小の代わりに使う。
// 上の 2 つとともに、譜面を作る側のスクリプトで使っていた値を引き継いだ
constexpr double rangeTopPercent = 97;
constexpr double rangeBottomPercent = 4;
constexpr double lookaheadSeconds = 0.004;
constexpr double holdSeconds = 0.09;
constexpr int maxLoudnessPasses = 8;
constexpr double loudnessTolerance = 0.01;

double percentile(std::vector<double> values, double percent) {
    std::sort(values.begin(), values.end());
    const double position = percent / 100 * static_cast<double>(values.size() - 1);
    const auto index = static_cast<std::size_t>(position);
    const auto next = std::min(index + 1, values.size() - 1);
    return std::lerp(values[index], values[next], position - std::floor(position));
}

float toGain(double db) {
    return static_cast<float>(std::pow(10, db / 20));
}

// 端の外の番号を、くり返す曲では反対側に、そうでなければ端に直す
std::size_t wrapIndex(std::ptrdiff_t index, std::size_t size, bool loops) {
    const auto length = static_cast<std::ptrdiff_t>(size);
    if (loops)
        return static_cast<std::size_t>(((index % length) + length) % length);
    return static_cast<std::size_t>(std::clamp<std::ptrdiff_t>(index, 0, length - 1));
}

class ActiveRange {
public:
    explicit ActiveRange(const std::vector<double>& curve)
        : threshold(percentile(curve, loudestPercent) - activeDepthDb), original(curve) {}

    // 曲線を縮めた後の幅。どこを数えるかは、縮める前の音量で決める
    double of(const std::vector<double>& curve) const {
        const auto values = pick(curve);
        return percentile(values, rangeTopPercent) - percentile(values, rangeBottomPercent);
    }
    double quietest() const { return percentile(pick(original), rangeBottomPercent); }
    bool isActive(std::size_t index) const { return original[index] > threshold; }

private:
    std::vector<double> pick(const std::vector<double>& curve) const {
        std::vector<double> values;
        for (std::size_t i = 0; i < curve.size(); ++i)
            if (isActive(i))
                values.push_back(curve[i]);
        return values;
    }

    double threshold;
    std::vector<double> original;
};

std::vector<double> smooth(const std::vector<double>& curve, bool loops) {
    constexpr int half = 15;
    std::vector<double> result(curve.size());
    for (std::size_t i = 0; i < curve.size(); ++i) {
        double sum = 0;
        double weights = 0;
        for (int offset = -half; offset <= half; ++offset) {
            const double weight = 0.5 + 0.5 * std::cos(std::numbers::pi * offset / (half + 1));
            sum += weight * curve[wrapIndex(static_cast<std::ptrdiff_t>(i) + offset, curve.size(), loops)];
            weights += weight;
        }
        result[i] = sum / weights;
    }
    return result;
}

void applyGainCurve(StereoSignal& signal, const std::vector<double>& gainsDb, bool loops) {
    const double window = std::min(static_cast<double>(signal.size()), curveWindowSeconds * sampleRate);
    for (std::size_t i = 0; i < signal.size(); ++i) {
        // 曲線の各点は、窓の中央の時刻の音量を表す
        const double position =
            (static_cast<double>(i) - window / 2) / std::lround(curveHopSeconds * sampleRate);
        const auto index = static_cast<std::ptrdiff_t>(std::floor(position));
        const double gain = std::lerp(gainsDb[wrapIndex(index, gainsDb.size(), loops)],
                                      gainsDb[wrapIndex(index + 1, gainsDb.size(), loops)],
                                      position - static_cast<double>(index));
        const float factor = toGain(gain);
        signal.left[i] *= factor;
        signal.right[i] *= factor;
    }
}

// ゆっくりした音量の動きだけを縮める。1 音ごとの強弱は 3 秒の窓に均されるので、そのまま残る
void compressRange(StereoSignal& signal, double targetDb, bool loops) {
    const auto curve = loudnessCurve(signal, curveWindowSeconds, curveHopSeconds, loops);
    const ActiveRange range(curve);
    if (range.of(curve) <= targetDb)
        return;
    auto level = curve;
    for (std::size_t i = 0; i < level.size(); ++i)
        if (!range.isActive(i))
            level[i] = std::max(level[i], range.quietest());
    level = smooth(level, loops);
    const double middle = percentile(level, 50);
    const auto gainsFor = [&](double amount) {
        auto gains = level;
        for (double& gain : gains)
            gain = amount * (middle - gain);
        return gains;
    };
    // 滑らかにした曲線で動かすぶん、幅は計算どおりには縮まない。目標に収まる弱さを探す
    double weak = 0;
    double strong = 1.5;
    for (int i = 0; i < 20; ++i) {
        const double amount = (weak + strong) / 2;
        auto result = gainsFor(amount);
        for (std::size_t k = 0; k < result.size(); ++k)
            result[k] += curve[k];
        (range.of(result) > targetDb ? weak : strong) = amount;
    }
    applyGainCurve(signal, gainsFor(strong), loops);
}

// 前後 half 個の最小値
std::vector<float> slidingMinimum(const std::vector<float>& values, std::ptrdiff_t half, bool loops) {
    const auto size = static_cast<std::ptrdiff_t>(values.size());
    const auto at = [&](std::ptrdiff_t i) { return values[wrapIndex(i, values.size(), loops)]; };
    std::vector<float> result(values.size());
    std::deque<std::ptrdiff_t> candidates;
    for (std::ptrdiff_t i = -half; i < size + half; ++i) {
        while (!candidates.empty() && at(candidates.back()) >= at(i))
            candidates.pop_back();
        candidates.push_back(i);
        if (candidates.front() < i - 2 * half)
            candidates.pop_front();
        if (i >= half)
            result[static_cast<std::size_t>(i - half)] = at(candidates.front());
    }
    return result;
}

// 前後 half 個の平均
std::vector<float> slidingMean(const std::vector<float>& values, std::ptrdiff_t half, bool loops) {
    const auto size = static_cast<std::ptrdiff_t>(values.size());
    const auto at = [&](std::ptrdiff_t i) {
        return static_cast<double>(values[wrapIndex(i, values.size(), loops)]);
    };
    double sum = 0;
    for (std::ptrdiff_t i = -half; i <= half; ++i)
        sum += at(i);
    std::vector<float> result(values.size());
    for (std::ptrdiff_t i = 0; i < size; ++i) {
        result[static_cast<std::size_t>(i)] = static_cast<float>(sum / static_cast<double>(2 * half + 1));
        sum += at(i + half + 1) - at(i - half);
    }
    return result;
}

// ピークの前から滑らかに下げる。最小値を取る幅を、均す幅の合計に揃えてあるので、上限は超えない
std::vector<float> limiterGains(const std::vector<float>& peaks, float gain, float ceiling, bool loops) {
    std::vector<float> gains(peaks.size());
    for (std::size_t i = 0; i < peaks.size(); ++i)
        gains[i] = std::min(1.0f, ceiling / std::max(1e-9f, peaks[i] * gain));
    const auto lookahead = static_cast<std::ptrdiff_t>(lookaheadSeconds * sampleRate);
    const auto hold = static_cast<std::ptrdiff_t>(holdSeconds * sampleRate / 2);
    gains = slidingMinimum(gains, lookahead + hold, loops);
    return slidingMean(slidingMean(gains, hold, loops), lookahead, loops);
}

} // namespace

double loudnessRange(const StereoSignal& signal, bool loops) {
    const auto curve = loudnessCurve(signal, curveWindowSeconds, curveHopSeconds, loops);
    return curve.empty() ? 0 : ActiveRange(curve).of(curve);
}

void shapeTone(StereoSignal& signal, const Master& master, bool loops) {
    if (master.highpassHz)
        applyFilter(signal, highpass(*master.highpassHz), loops);
    for (const auto& band : master.eq)
        applyFilter(signal, peaking(band.hz, band.gainDb, band.q), loops);
    if (master.rangeDb)
        compressRange(signal, *master.rangeDb, loops);
}

void matchLoudness(StereoSignal& signal, const Master& master, bool loops) {
    double loudness = integratedLoudness(signal, loops);
    if (loudness <= silentLufs)
        return;
    const auto peaks = truePeakEnvelope(signal, loops);
    const float ceiling = toGain(master.peakDb);
    // リミッターで下がったぶんを足し直す。毎回、元の音からかけ直す
    double gainDb = master.lufs - loudness;
    StereoSignal result;
    for (int pass = 0; pass < maxLoudnessPasses; ++pass) {
        const auto gains = limiterGains(peaks, toGain(gainDb), ceiling, loops);
        result = signal;
        const float makeup = toGain(gainDb);
        for (std::size_t i = 0; i < result.size(); ++i) {
            const float gain = gains[i] * makeup;
            result.left[i] *= gain;
            result.right[i] *= gain;
        }
        loudness = integratedLoudness(result, loops);
        if (std::abs(master.lufs - loudness) < loudnessTolerance)
            break;
        gainDb += master.lufs - loudness;
    }
    signal = std::move(result);
    // 音量を動かしたことで、標本の間のピークがわずかに変わる
    if (const double over = truePeakDb(signal, loops) - master.peakDb; over > 0)
        applyGain(signal, toGain(-over));
}

} // namespace pipopipo
