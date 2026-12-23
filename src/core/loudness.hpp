#pragma once

#include <vector>

#include "core/signal.hpp"

namespace pipopipo {

// 音がないときの音量 (LUFS)
inline constexpr double silentLufs = -120;

// windowSeconds ごとの音量 (LUFS) を hopSeconds 間隔で測る。くり返す曲では、窓が終わりから頭へ続く
std::vector<double> loudnessCurve(const StereoSignal& signal, double windowSeconds, double hopSeconds,
                                  bool loops);

// 曲全体の音量 (ITU-R BS.1770 の integrated loudness)
double integratedLoudness(const StereoSignal& signal, bool loops);

// 標本の間も含めた、各標本の近くの最大値。補間した波形で測る (トゥルーピーク)
std::vector<float> truePeakEnvelope(const StereoSignal& signal, bool loops);
double truePeakDb(const StereoSignal& signal, bool loops);

} // namespace pipopipo
