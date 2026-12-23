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

double valueBefore(const Curve& curve, double beat) {
    const auto next =
        std::lower_bound(curve.begin(), curve.end(), beat,
                         [](const ControlPoint& point, double value) { return point.beat < value; });
    if (next == curve.begin() || next == curve.end())
        return interpolate(curve, beat);
    const auto& previous = *(next - 1);
    return std::lerp(previous.value, next->value, (beat - previous.beat) / (next->beat - previous.beat));
}

} // namespace pipopipo
