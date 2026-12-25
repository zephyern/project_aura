// SPDX-FileCopyrightText: 2025-2026 Volodymyr Papush (21CNCStudio)
// SPDX-License-Identifier: GPL-3.0-or-later
// GPL-3.0-or-later: https://www.gnu.org/licenses/gpl-3.0.html
// Want to use this code in a commercial product while keeping modifications proprietary?
// Purchase a Commercial License: see COMMERCIAL_LICENSE_SUMMARY.md

#include "ui/UiController.h"

#include <cmath>
#include <string.h>
#include <time.h>

#include "config/AppConfig.h"
#include "modules/ChartsHistory.h"
#include "ui/UiText.h"
#include "ui/ui.h"

#include "ui/UiControllerGraphsShared.h"

void UiController::ensure_pressure_graph_overlays() {
    ensure_graph_stat_overlays(
        objects.chart_pressure_info,
        pressure_graph_label_min_,
        pressure_graph_label_now_,
        pressure_graph_label_max_);
}

void UiController::update_pressure_graph_overlays(bool has_values,
                                                  float min_pressure,
                                                  float max_pressure,
                                                  float latest_pressure) {
    if (!objects.chart_pressure_info) {
        return;
    }

    ensure_pressure_graph_overlays();
    if (!pressure_graph_label_min_ || !pressure_graph_label_now_ || !pressure_graph_label_max_) {
        return;
    }

    style_graph_stat_overlays(objects.chart_pressure_info, pressure_graph_label_min_, pressure_graph_label_now_, pressure_graph_label_max_);

    if (!has_values) {
        safe_label_set_text(pressure_graph_label_min_, "MIN --");
        safe_label_set_text(pressure_graph_label_now_, "NOW --");
        safe_label_set_text(pressure_graph_label_max_, "MAX --");
        return;
    }

    char min_buf[32];
    char now_buf[32];
    char max_buf[32];
    const char *unit = pressure_display_unit();
    if (pressure_display_uses_inhg()) {
        snprintf(min_buf, sizeof(min_buf), "MIN %.2f %s", min_pressure, unit);
        snprintf(now_buf, sizeof(now_buf), "NOW %.2f %s", latest_pressure, unit);
        snprintf(max_buf, sizeof(max_buf), "MAX %.2f %s", max_pressure, unit);
    } else {
        snprintf(min_buf, sizeof(min_buf), "MIN %.1f %s", min_pressure, unit);
        snprintf(now_buf, sizeof(now_buf), "NOW %.1f %s", latest_pressure, unit);
        snprintf(max_buf, sizeof(max_buf), "MAX %.1f %s", max_pressure, unit);
    }
    safe_label_set_text(pressure_graph_label_min_, min_buf);
    safe_label_set_text(pressure_graph_label_now_, now_buf);
    safe_label_set_text(pressure_graph_label_max_, max_buf);
}

void UiController::ensure_pressure_time_labels() {
    ensure_graph_time_labels(
        objects.pressure_info_graph,
        objects.chart_pressure_info,
        pressure_graph_time_labels_,
        kGraphTimeTickCount);
}

void UiController::update_pressure_time_labels() {
    update_graph_time_labels(
        objects.pressure_info_graph,
        objects.chart_pressure_info,
        pressure_graph_time_labels_,
        kGraphTimeTickCount,
        pressure_graph_points());
}

void UiController::update_pressure_info_graph() {
    if (!objects.chart_pressure_info) {
        return;
    }

    const uint8_t vertical_divisions = graph_vertical_divisions_for_range(pressure_graph_range_);
    apply_standard_info_chart_theme(objects.chart_pressure_info, 5, vertical_divisions);

    const uint16_t points = pressure_graph_points();
    lv_chart_series_t *series = ensure_info_chart_series(objects.chart_pressure_info, points);
    if (!series) {
        return;
    }

    const float point_scale = pressure_display_uses_inhg() ? 100.0f : 10.0f;
    const GraphSeriesStats stats = populate_info_chart_series(objects.chart_pressure_info,
                                                              series,
                                                              points,
                                                              pressure_graph_range_,
                                                              static_cast<int>(ChartsHistory::METRIC_PRESSURE),
                                                              point_scale,
                                                              false,
                                                              GraphValueTransform::Pressure);
    const bool has_values = stats.has_values;
    float min_p = stats.min_value;
    float max_p = stats.max_value;
    float latest_p = stats.latest_value;

    const float fallback_pressure = pressure_to_display(1013.0f);
    float scale_min = has_values ? stats.scale_min : fallback_pressure;
    float scale_max = has_values ? stats.scale_max : fallback_pressure;
    ChartValueAxis::Limits axis_limits;
    axis_limits.min_span = pressure_display_uses_inhg() ? 0.06f : 2.0f;
    axis_limits.point_scale = point_scale;
    GraphAxisRange axis;
    if (!apply_chart_axis(objects.chart_pressure_info, scale_min, scale_max, axis_limits,
                          pressure_display_unit(), vertical_divisions,
                          ChartStockAxis::pressure(scale_min, scale_max, latest_p, fallback_pressure,
                                                   pressure_display_uses_inhg(), point_scale),
                          axis)) {
        return;
    }

    if (has_values) {
        if (!std::isfinite(latest_p)) {
            latest_p = max_p;
        }
        update_pressure_graph_overlays(true, min_p, max_p, latest_p);
    } else {
        update_pressure_graph_overlays(false, fallback_pressure, fallback_pressure, fallback_pressure);
    }
    pin_graph_tags(objects.chart_pressure_info, pressure_graph_label_min_, pressure_graph_label_now_, pressure_graph_label_max_);
    update_pressure_time_labels();

    lv_chart_refresh(objects.chart_pressure_info);
    mark_active_graph_refreshed(info_sensor, pressure_graph_range_, points);
}
