// SPDX-FileCopyrightText: 2025-2026 Volodymyr Papush (21CNCStudio)
// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

// The stock value range of the single-sensor charts. Every formula below is
// the one the charts used before the value scale was added, moved here
// unchanged (standard() was UiController::compute_standard_graph_axis; the
// other three were written inline in update_temperature_info_graph,
// update_humidity_info_graph and update_pressure_info_graph).

#include "ui/ChartStockAxis.h"

#include <cmath>

#include "ui/UiControllerGraphsShared.h"

namespace ChartStockAxis {

Range standard(float scale_min, float scale_max, float latest_value, const Config &config) {
    Range range{};
    const float min_span = (std::isfinite(config.min_span) && config.min_span > 0.0f) ? config.min_span : 1.0f;
    const float fallback_half_span = (std::isfinite(config.fallback_half_span) && config.fallback_half_span > 0.0f)
        ? config.fallback_half_span
        : min_span;

    float scale_span = scale_max - scale_min;
    if (!std::isfinite(scale_span) || scale_span < min_span) {
        scale_span = min_span;
    }

    float step = graph_nice_step(scale_span / 4.0f);
    if (!std::isfinite(step) || step <= 0.0f) {
        step = config.fallback_step;
    }
    if (!std::isfinite(step) || step <= 0.0f) {
        step = config.last_resort_step;
    }
    if (!std::isfinite(step) || step <= 0.0f) {
        step = 1.0f;
    }

    float y_min_f = floorf((scale_min - (step * 0.9f)) / step) * step;
    float y_max_f = ceilf((scale_max + (step * 0.9f)) / step) * step;
    if ((y_max_f - y_min_f) < (step * 2.0f)) {
        y_min_f -= step;
        y_max_f += step;
    }
    if (!std::isfinite(y_min_f) || !std::isfinite(y_max_f) || y_max_f <= y_min_f) {
        const float center = std::isfinite(latest_value) ? latest_value : config.fallback_center;
        y_min_f = center - fallback_half_span;
        y_max_f = center + fallback_half_span;
    }
    if (config.clamp_min_zero && y_min_f < 0.0f) {
        y_min_f = 0.0f;
    }
    if (config.ensure_display_span_after_clamp && y_max_f <= y_min_f) {
        y_max_f = y_min_f + step;
    }

    const float coord_scale = (std::isfinite(config.point_scale) && config.point_scale > 0.0f) ? config.point_scale : 1.0f;
    int32_t y_min = static_cast<int32_t>(floorf(y_min_f * coord_scale));
    int32_t y_max = static_cast<int32_t>(ceilf(y_max_f * coord_scale));
    if (y_max <= y_min) {
        const int32_t span = (config.min_coord_span > 0) ? config.min_coord_span : 1;
        y_max = static_cast<int32_t>(y_min + span);
    }

    int32_t horizontal_divisions = static_cast<int32_t>(lroundf((y_max_f - y_min_f) / step));
    if (horizontal_divisions < 3) {
        horizontal_divisions = 3;
    }
    if (horizontal_divisions > 12) {
        horizontal_divisions = 12;
    }

    range.y_min_display = y_min_f;
    range.y_max_display = y_max_f;
    range.step = step;
    range.y_min = y_min;
    range.y_max = y_max;
    range.horizontal_divisions = static_cast<uint8_t>(horizontal_divisions);
    return range;
}

Range temperature(float scale_min, float scale_max, float latest_value, const TemperatureConfig &config) {
    const float min_span = config.min_span;
    const float span = scale_max - scale_min;
    float scale_span = span;
    if (!std::isfinite(scale_span) || scale_span < min_span) {
        scale_span = min_span;
    }
    float step = graph_nice_step(scale_span / 4.0f);
    if (!std::isfinite(step) || step <= 0.0f) {
        step = config.units_c ? 0.5f : 1.0f;
    }
    float y_min_f = floorf((scale_min - (step * 0.9f)) / step) * step;
    float y_max_f = ceilf((scale_max + (step * 0.9f)) / step) * step;
    if ((y_max_f - y_min_f) < (step * 2.0f)) {
        y_min_f -= step;
        y_max_f += step;
    }
    if (!std::isfinite(y_min_f) || !std::isfinite(y_max_f) || y_max_f <= y_min_f) {
        const float center = std::isfinite(latest_value) ? latest_value : config.fallback;
        y_min_f = center - min_span;
        y_max_f = center + min_span;
    }

    int32_t y_min = static_cast<int32_t>(floorf(y_min_f * 10.0f));
    int32_t y_max = static_cast<int32_t>(ceilf(y_max_f * 10.0f));
    if (y_max <= y_min) {
        y_max = static_cast<int32_t>(y_min + 10);
    }
    if ((y_max - y_min) < 10) {
        const int32_t center = static_cast<int32_t>((y_min + y_max) / 2);
        y_min = static_cast<int32_t>(center - 5);
        y_max = static_cast<int32_t>(center + 5);
    }
    int32_t horizontal_divisions = static_cast<int32_t>(lroundf((y_max_f - y_min_f) / step));
    const int32_t horizontal_min = (config.horizontal_divisions_min > 0)
        ? static_cast<int32_t>(config.horizontal_divisions_min)
        : 3;
    const int32_t horizontal_max = (config.horizontal_divisions_max >= config.horizontal_divisions_min &&
                                    config.horizontal_divisions_max > 0)
        ? static_cast<int32_t>(config.horizontal_divisions_max)
        : 12;
    if (horizontal_divisions < horizontal_min) {
        horizontal_divisions = horizontal_min;
    }
    if (horizontal_divisions > horizontal_max) {
        horizontal_divisions = horizontal_max;
    }

    Range range{};
    range.y_min_display = y_min_f;
    range.y_max_display = y_max_f;
    range.step = step;
    range.y_min = y_min;
    range.y_max = y_max;
    range.horizontal_divisions = static_cast<uint8_t>(horizontal_divisions);
    return range;
}

Range humidity(float scale_min, float scale_max) {
    float scale_span = scale_max - scale_min;
    if (!std::isfinite(scale_span) || scale_span < 10.0f) {
        scale_span = 10.0f;
    }

    float step = graph_nice_step(scale_span / 4.0f);
    if (!std::isfinite(step) || step <= 0.0f) {
        step = 5.0f;
    }

    float y_min_f = floorf((scale_min - (step * 0.9f)) / step) * step;
    float y_max_f = ceilf((scale_max + (step * 0.9f)) / step) * step;
    if ((y_max_f - y_min_f) < (step * 2.0f)) {
        y_min_f -= step;
        y_max_f += step;
    }
    if (!std::isfinite(y_min_f) || !std::isfinite(y_max_f) || y_max_f <= y_min_f) {
        y_min_f = 0.0f;
        y_max_f = 100.0f;
    }

    if (y_min_f < 0.0f) {
        y_min_f = 0.0f;
    }
    if (y_max_f > 100.0f) {
        y_max_f = 100.0f;
    }
    if (y_max_f <= y_min_f) {
        y_min_f = 0.0f;
        y_max_f = 100.0f;
    }

    int32_t y_min = static_cast<int32_t>(floorf(y_min_f * 10.0f));
    int32_t y_max = static_cast<int32_t>(ceilf(y_max_f * 10.0f));
    if (y_max <= y_min) {
        y_max = static_cast<int32_t>(y_min + 10);
    }

    int32_t horizontal_divisions = static_cast<int32_t>(lroundf((y_max_f - y_min_f) / step));
    if (horizontal_divisions < 3) {
        horizontal_divisions = 3;
    }
    if (horizontal_divisions > 12) {
        horizontal_divisions = 12;
    }

    Range range{};
    range.y_min_display = y_min_f;
    range.y_max_display = y_max_f;
    range.step = step;
    range.y_min = y_min;
    range.y_max = y_max;
    range.horizontal_divisions = static_cast<uint8_t>(horizontal_divisions);
    return range;
}

Range pressure(float scale_min, float scale_max, float latest_value, float fallback, bool inhg, float point_scale) {
    float scale_span = scale_max - scale_min;
    const float min_span = inhg ? 0.06f : 2.0f;
    if (!std::isfinite(scale_span) || scale_span < min_span) {
        scale_span = min_span;
    }

    float step = graph_nice_step(scale_span / 4.0f);
    if (!std::isfinite(step) || step <= 0.0f) {
        step = inhg ? 0.02f : 0.5f;
    }

    float y_min_f = floorf((scale_min - (step * 0.9f)) / step) * step;
    float y_max_f = ceilf((scale_max + (step * 0.9f)) / step) * step;
    if ((y_max_f - y_min_f) < (step * 2.0f)) {
        y_min_f -= step;
        y_max_f += step;
    }
    if (!std::isfinite(y_min_f) || !std::isfinite(y_max_f) || y_max_f <= y_min_f) {
        const float center = std::isfinite(latest_value) ? latest_value : fallback;
        y_min_f = center - min_span;
        y_max_f = center + min_span;
    }

    int32_t y_min = static_cast<int32_t>(floorf(y_min_f * point_scale));
    int32_t y_max = static_cast<int32_t>(ceilf(y_max_f * point_scale));
    if (y_max <= y_min) {
        const int32_t scaled_step = static_cast<int32_t>(lroundf(step * point_scale));
        y_max = static_cast<int32_t>(y_min + (scaled_step > 0 ? scaled_step : 1));
    }

    int32_t horizontal_divisions = static_cast<int32_t>(lroundf((y_max_f - y_min_f) / step));
    if (horizontal_divisions < 3) {
        horizontal_divisions = 3;
    }
    if (horizontal_divisions > 12) {
        horizontal_divisions = 12;
    }

    Range range{};
    range.y_min_display = y_min_f;
    range.y_max_display = y_max_f;
    range.step = step;
    range.y_min = y_min;
    range.y_max = y_max;
    range.horizontal_divisions = static_cast<uint8_t>(horizontal_divisions);
    return range;
}

} // namespace ChartStockAxis
