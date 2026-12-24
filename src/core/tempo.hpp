#pragma once

#include <vector>

#include "core/curve.hpp"

namespace pipopipo {

inline constexpr double defaultTempo = 120;

// この拍を、この秒に合わせる
struct SyncPoint {
    double beat = 0;
    double seconds = 0;
};

// sync の点で区切った区間
struct TempoSection {
    double fromBeat = 0;
    double toBeat = 0;
    double seconds = 0; // 伸縮した後の長さ
    double stretch = 1; // tempo に書いた速さで進めたときの長さに対する比
    double slowest = 0; // 伸縮した後のテンポの範囲
    double fastest = 0;
};

// 拍を秒に直す。tempo が揺れの形を決め、sync が区間ごとに全体を伸縮して秒に合わせる。
// 最後の sync より後は伸縮しない
class TempoMap {
public:
    TempoMap(double beatsPerMinute = defaultTempo);
    // tempo の値は 1 分あたりの拍数。sync は拍 0 = 0 秒を除き、拍も秒も増える順に並べる
    TempoMap(Curve tempo, const std::vector<SyncPoint>& sync);

    double secondsAt(double beat) const;
    const std::vector<TempoSection>& sections() const { return stretched; }

private:
    // sync を考えない、tempo だけで進めた秒
    double writtenSecondsAt(double beat) const;

    Curve tempo;
    std::vector<double> pointSeconds; // tempo の各点の、writtenSecondsAt の値
    std::vector<TempoSection> stretched;
};

} // namespace pipopipo
