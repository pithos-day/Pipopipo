#include "core/curve.hpp"

#include <algorithm>
#include <cmath>

namespace pipopipo {

double interpolate(const Curve& curve, double beat) {
    const auto next =
        std::upper_bound(curve.begin(), curve.end(), beat,
                         [](double value, const ControlPoint& point) { return value < point.beat; });
    if (next == curve.begin())
        return curve.front().value;
    if (next == curve.end())
        return curve.back().value;
    const auto& previous = *(next - 1);
    return std::lerp(previous.value, next->value, (beat - previous.beat) / (next->beat - previous.beat));
}

} // namespace pipopipo
