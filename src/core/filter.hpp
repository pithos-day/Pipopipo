#pragma once

#include "core/signal.hpp"

namespace pipopipo {

// 2 次の IIR フィルター。a0 は 1 に揃えてある
struct Biquad {
    double b0 = 1;
    double b1 = 0;
    double b2 = 0;
    double a1 = 0;
    double a2 = 0;
};

Biquad highpass(double hz);
Biquad peaking(double hz, double gainDb, double q);

// くり返す曲では、1 周ぶん空回しして、頭から前の周の続きとして計算する
void applyFilter(StereoSignal& signal, const Biquad& filter, bool loops);

} // namespace pipopipo
