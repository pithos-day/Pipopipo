#pragma once

#include <vector>

namespace pipopipo {

struct ControlPoint {
    double beat = 0;
    double value = 0;
};

// 点の間を直線でつないだ折れ線。拍の順に並べる。同じ拍に 2 点あれば、そこで値が飛ぶ
using Curve = std::vector<ControlPoint>;

// 端の外は端の値を保つ。値が飛ぶ拍では、飛んだ後の値を返す
double interpolate(const Curve& curve, double beat);
// 値が飛ぶ拍では、飛ぶ前の値を返す
double valueBefore(const Curve& curve, double beat);

} // namespace pipopipo
