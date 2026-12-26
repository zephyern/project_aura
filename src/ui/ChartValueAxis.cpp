// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/ChartValueAxis.h"

#include <math.h>
#include <stdio.h>

namespace ChartValueAxis {

bool fit(float low, float high, const Limits &limits, Range &out) {
    if (!isfinite(low) || !isfinite(high) || low > high) return false;
    if (!isfinite(limits.point_scale) || limits.point_scale <= 0.0f) return false;
    if (limits.has_ceiling && !isfinite(limits.ceiling)) return false;

    // The axis fits the readings themselves. Readings within kFlatSpanSteps
    // stored steps (1 / point_scale) of each other, a flat line included, get
    // an axis of exactly that many stored steps, one per grid division, laid
    // around the readings; anything wider gets the smallest round axis.
    MultiChartAxis::Axis axis;
    const long low_coord = lroundf(low * limits.point_scale);
    const long high_coord = lroundf(high * limits.point_scale);
    if (high_coord - low_coord <= kFlatSpanSteps) {
        long min_coord = low_coord - (kFlatSpanSteps - (high_coord - low_coord)) / 2;
        // Moved inside a limit instead of past it.
        if (limits.floor_zero && min_coord < 0) min_coord = 0;
        if (limits.has_ceiling) {
            const long ceiling_coord = lroundf(limits.ceiling * limits.point_scale);
            if (min_coord + kFlatSpanSteps > ceiling_coord) min_coord = ceiling_coord - kFlatSpanSteps;
        }
        if (min_coord > low_coord || min_coord + kFlatSpanSteps < high_coord) return false;
        axis.step = 1.0f / limits.point_scale;
        axis.min = static_cast<float>(min_coord) * axis.step;
        axis.scale = limits.point_scale;
        const float exponent = floorf(log10f(axis.step));
        axis.decimals = exponent < 0.0f ? static_cast<uint8_t>(-exponent) : 0;
    } else if (!MultiChartAxis::fit(low, high, axis)) {
        return false;
    }
    // Keep the top label at the ceiling when the round axis would pass it
    // (e.g. 105 % humidity), as long as the axis still holds every value.
    if (limits.has_ceiling && axis.max() > limits.ceiling) {
        const float shifted = limits.ceiling - axis.step * MultiChartAxis::kDivisions;
        if (shifted <= low && (!limits.floor_zero || shifted >= 0.0f)) axis.min = shifted;
    }

    const long coord_min = lroundf(axis.min * limits.point_scale);
    const long coord_max = lroundf(axis.max() * limits.point_scale);
    if (coord_max <= coord_min || coord_min < INT32_MIN || coord_max > INT32_MAX) return false;
    out.axis = axis;
    out.coord_min = static_cast<int32_t>(coord_min);
    out.coord_max = static_cast<int32_t>(coord_max);
    return true;
}

float labelValue(const MultiChartAxis::Axis &axis, uint8_t index) {
    return axis.min + axis.step * static_cast<float>(index);
}

bool formatLabel(float value, uint8_t decimals, const char *unit, char *buf, size_t len) {
    if (!buf || len == 0) return false;
    // -0.0 would print as "-0".
    if (value == 0.0f) value = 0.0f;
    const int written = snprintf(buf, len, "%.*f%s", static_cast<int>(decimals), static_cast<double>(value),
                                 unit ? unit : "");
    return written > 0 && static_cast<size_t>(written) < len;
}

int32_t marginFor(int32_t widest_px) {
    const int32_t needed = widest_px + kLabelGapPx;
    return needed > kMinMarginPx ? needed : kMinMarginPx;
}

} // namespace ChartValueAxis
