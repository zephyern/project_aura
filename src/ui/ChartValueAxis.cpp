// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/ChartValueAxis.h"

#include <math.h>
#include <stdio.h>

namespace ChartValueAxis {

bool fit(float low, float high, const Limits &limits, Range &out) {
    if (!isfinite(low) || !isfinite(high) || low > high) return false;
    if (!isfinite(limits.min_span) || limits.min_span <= 0.0f) return false;
    if (!isfinite(limits.point_scale) || limits.point_scale <= 0.0f) return false;
    if (limits.has_ceiling && !isfinite(limits.ceiling)) return false;

    if (high - low < limits.min_span) {
        const float center = (low + high) / 2.0f;
        low = center - limits.min_span / 2.0f;
        high = center + limits.min_span / 2.0f;
    }
    // Widening a span near a limit moves it inside the limit instead of past it.
    if (limits.floor_zero && low < 0.0f) {
        high -= low;
        low = 0.0f;
    }
    if (limits.has_ceiling && high > limits.ceiling) {
        low -= high - limits.ceiling;
        high = limits.ceiling;
        if (limits.floor_zero && low < 0.0f) low = 0.0f;
    }
    if (low > high) return false;

    MultiChartAxis::Axis axis;
    if (!MultiChartAxis::fit(low, high, axis)) return false;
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
