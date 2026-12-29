// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

// The charts of the four derived readings (dew point, absolute humidity, mold
// risk, AQI) on their info pages, behind charts.derived_enabled
// (docs/CHARTS_HISTORY.md, "Derived readings"). With the switch off none of
// this shows: the pages stay the author's text pages.
//
// Dew point, absolute humidity and mold risk borrow the RH chart panel: it
// moves into the page shown (rh_info, ah_info, mr_info or dp_info) and shares
// the RH page's range buttons and range. AQI borrows the HCHO panel, which
// already sits on its page. 1h/3h/24h points are worked out at draw time from
// ChartsHistory's five-minute entries (DerivedChart::sample); Month, Year and
// Lifetime read the derived columns of the SD history log.

#include "ui/UiController.h"

#include <cmath>
#include <stdio.h>

#include "core/Logger.h"
#include "ui/DerivedChart.h"
#include "ui/UiControllerGraphsShared.h"
#include "ui/UiLocalization.h"
#include "ui/UiText.h"
#include "ui/ui.h"

namespace {

constexpr const char *kTag = "DerivedChart";

}  // namespace

UiController::GraphZoneTone UiController::derived_zone_tone(DerivedChart::Tone tone) {
    switch (tone) {
        case DerivedChart::Tone::Green: return GRAPH_ZONE_GREEN;
        case DerivedChart::Tone::Yellow: return GRAPH_ZONE_YELLOW;
        case DerivedChart::Tone::Orange: return GRAPH_ZONE_ORANGE;
        case DerivedChart::Tone::Red: return GRAPH_ZONE_RED;
    }
    return GRAPH_ZONE_NONE;
}

bool UiController::derived_charts_enabled() const {
    return storage.config().charts.derived_enabled;
}

bool UiController::derived_id_of(InfoSensor sensor, DerivedMetrics::Id &id) {
    switch (sensor) {
        case INFO_DP: id = DerivedMetrics::DEW_POINT; return true;
        case INFO_AH: id = DerivedMetrics::ABS_HUMIDITY; return true;
        case INFO_MR: id = DerivedMetrics::MOLD_RISK; return true;
        case INFO_AQI: id = DerivedMetrics::AQI; return true;
        default: return false;
    }
}

bool UiController::derived_chart_sensor(InfoSensor sensor) const {
    DerivedMetrics::Id id = DerivedMetrics::COUNT;
    return derived_id_of(sensor, id) && DerivedChart::hasChart(derived_charts_enabled());
}

bool UiController::humidity_chart_sensor(InfoSensor sensor) const {
    if (sensor == INFO_RH) return true;
    return sensor != INFO_AQI && derived_chart_sensor(sensor);
}

void UiController::sync_humidity_chart_host(bool graph_mode) {
    // The page the RH chart panel belongs in now: the derived page shown when
    // its chart is on, else its own RH page.
    const bool derived = (info_sensor != INFO_RH) && humidity_chart_sensor(info_sensor);
    lv_obj_t *host = objects.rh_info;
    if (derived) {
        switch (info_sensor) {
            case INFO_AH: host = objects.ah_info; break;
            case INFO_MR: host = objects.mr_info; break;
            case INFO_DP: host = objects.dp_info; break;
            default: break;
        }
    }
    // While the chart is full screen its panel is on the full-screen host;
    // ChartFullScreenView puts it back where it was.
    if (objects.rh_info_graph && host && !chart_full_saved_.panel &&
        lv_obj_get_parent(objects.rh_info_graph) != host) {
        lv_obj_set_parent(objects.rh_info_graph, host);
    }
    sync_humidity_range_row(graph_mode && humidity_chart_sensor(info_sensor));
    // The derived page's band text gives way to the chart, as RH's does.
    const bool text_shown = !(derived && graph_mode);
    switch (info_sensor) {
        case INFO_AH:
            set_visible(objects.label_ah_excellent, text_shown);
            set_visible(objects.label_ah_acceptable, text_shown);
            set_visible(objects.label_ah_uncomfortable, text_shown);
            set_visible(objects.label_ah_poor, text_shown);
            break;
        case INFO_MR:
            set_visible(objects.label_rh_excellent_1, text_shown);
            set_visible(objects.label_rh_acceptable_1, text_shown);
            set_visible(objects.label_rh_uncomfortable_1, text_shown);
            set_visible(objects.label_rh_poor_1, text_shown);
            break;
        case INFO_DP:
            set_visible(objects.label_dp_excellent_1, text_shown);
            set_visible(objects.label_dp_acceptable_1, text_shown);
            set_visible(objects.label_dp_uncomfortable_1, text_shown);
            set_visible(objects.label_dp_poor_1, text_shown);
            break;
        default:
            break;
    }
}

void UiController::sync_humidity_range_row(bool chart_row) {
    // Not built yet (a main-screen card picked the sensor first): the build
    // runs restore_sensor_info_selection again, which comes back here.
    if (!objects.page_sensors_info) return;
    RangeRowView::Row row;
    row.chart = objects.chart_rh_info;
    lv_obj_t *const ranges[RangeRow::kMaxRangeButtons] = {
        objects.btn_rh_range_1h, objects.btn_rh_range_3h, objects.btn_rh_range_24h,
        objects.btn_rh_range_month, objects.btn_rh_range_year, objects.btn_rh_range_all};
    for (size_t i = 0; i < RangeRow::kMaxRangeButtons; ++i) {
        row.ranges[i] = ranges[i];
        row.labels[i] = RangeRowView::labelOf(ranges[i]);
    }
    row.pairs[0][0] = objects.btn_ah_info;
    row.pairs[0][1] = objects.btn_rh_info;
    row.pairs[1][0] = objects.btn_mr_info;
    row.pairs[1][1] = objects.btn_dp_info;
    if (!RangeRowView::capture(row, humidity_row_saved_)) {
        LOGE(kTag, "humidity row buttons missing; range and pair buttons left in place");
        return;
    }
    const RangeRowView::Fonts fonts{UiLocalization::bodyFont18(ui_language), UiLocalization::bodyFont14(ui_language)};
    if (!chart_row) {
        RangeRowView::restore(row, humidity_row_saved_, fonts);
        return;
    }
    // Full screen: the chart is resized and the range buttons hidden, so the
    // row keeps the places it had; leaving puts the chart back first.
    if (chart_full_saved_.panel) return;
    // Month, Year and All show with long-term history (sync_long_range_buttons).
    const size_t shown = long_ranges_enabled() ? RangeRow::kMaxRangeButtons : 3U;
    const RangeRowView::Pair pair = (info_sensor == INFO_MR || info_sensor == INFO_DP) ? RangeRowView::Pair::MrDp
                                                                                       : RangeRowView::Pair::RhAh;
    if (!RangeRowView::apply(row, humidity_row_saved_, shown, pair, chart_fullscreen_enabled(), fonts)) {
        LOGE(kTag, "humidity row does not fit; range and pair buttons left in place");
    }
}

void UiController::set_aqi_info_mode(bool graph_mode) {
    // The HCHO panel's range buttons and flags; then the AQI page's own text.
    set_hcho_info_mode(graph_mode);
    set_visible(objects.hcho_info_thresholds, false);
    set_visible(objects.label_hcho_text, false);
    set_visible(objects.label_aqi_text, true);
    set_visible(objects.aqi_info_thresholds, !graph_mode);
}

void UiController::set_hcho_page_mode(bool graph_mode) {
    if (info_sensor == INFO_AQI && derived_chart_sensor(INFO_AQI)) {
        set_aqi_info_mode(graph_mode);
    } else {
        set_hcho_info_mode(graph_mode);
    }
}

void UiController::update_derived_info_graph() {
    DerivedMetrics::Id id = DerivedMetrics::COUNT;
    if (!derived_id_of(info_sensor, id)) {
        LOGE(kTag, "no derived chart for sensor %d", static_cast<int>(info_sensor));
        return;
    }
    const bool aqi = (id == DerivedMetrics::AQI);
    lv_obj_t *chart = aqi ? objects.chart_hcho_info : objects.chart_rh_info;
    if (!chart) {
        return;
    }
    const TempGraphRange range = aqi ? hcho_graph_range_ : rh_graph_range_;
    const uint8_t vertical_divisions = graph_vertical_divisions_for_range(range);
    apply_standard_info_chart_theme(chart, 5, vertical_divisions);

    const uint16_t points = aqi ? hcho_graph_points() : humidity_graph_points();
    lv_chart_series_t *series = ensure_info_chart_series(chart, points);
    if (!series) {
        return;
    }

    // Per reading: chart scale, unit and stock axis (our picks, sized like
    // the neighbouring charts); dew point is a temperature in the user's unit.
    float point_scale = 1.0f;
    GraphValueTransform transform = GraphValueTransform::None;
    const char *unit = "";        // the value scale's unit
    const char *tag_unit = "";    // after the MIN/NOW/MAX values, as the other charts write it
    const char *value_format = "%.0f";
    ChartValueAxis::Limits axis_limits;
    ChartStockAxis::Config stock_config;
    stock_config.clamp_min_zero = true;
    switch (id) {
        case DerivedMetrics::DEW_POINT:
            point_scale = 10.0f;
            transform = GraphValueTransform::Temperature;
            unit = temp_units_c ? UiText::UnitC() : UiText::UnitF();
            tag_unit = unit;
            value_format = "%.1f";
            break;
        case DerivedMetrics::ABS_HUMIDITY:
            point_scale = 10.0f;
            unit = "g/m3";
            tag_unit = " g/m3";
            value_format = "%.1f";
            axis_limits.floor_zero = true;
            stock_config.fallback_center = 10.0f;
            stock_config.min_span = 4.0f;
            stock_config.fallback_half_span = 4.0f;
            stock_config.fallback_step = 2.0f;
            break;
        case DerivedMetrics::MOLD_RISK:
            unit = "idx";
            tag_unit = " idx";
            axis_limits.floor_zero = true;
            axis_limits.has_ceiling = true;
            axis_limits.ceiling = 10.0f;
            stock_config.fallback_center = 5.0f;
            stock_config.min_span = 10.0f;
            stock_config.fallback_half_span = 5.0f;
            stock_config.fallback_step = 2.0f;
            break;
        case DerivedMetrics::AQI:
            unit = "idx";
            tag_unit = " idx";
            axis_limits.floor_zero = true;
            axis_limits.has_ceiling = true;
            axis_limits.ceiling = 100.0f;
            stock_config.fallback_center = 25.0f;
            stock_config.min_span = 50.0f;
            stock_config.fallback_half_span = 25.0f;
            stock_config.fallback_step = 10.0f;
            break;
        case DerivedMetrics::COUNT:
            return;
    }
    axis_limits.point_scale = point_scale;
    stock_config.point_scale = point_scale;

    const GraphSeriesStats stats = populate_info_chart_series(chart, series, points, range,
                                                              DerivedMetrics::metricId(id), point_scale, false,
                                                              transform);
    const bool has_values = stats.has_values;
    const float fallback = (id == DerivedMetrics::DEW_POINT) ? (temp_units_c ? 10.0f : 50.0f)
                                                             : stock_config.fallback_center;
    const float scale_min = has_values ? stats.scale_min : fallback;
    const float scale_max = has_values ? stats.scale_max : fallback;
    float latest = stats.latest_value;
    if (has_values && !std::isfinite(latest)) {
        latest = stats.max_value;
    }

    ChartStockAxis::Range stock;
    if (id == DerivedMetrics::DEW_POINT) {
        ChartStockAxis::TemperatureConfig temp_config;
        temp_config.min_span = temp_units_c ? 2.0f : 3.5f;
        temp_config.fallback = fallback;
        temp_config.units_c = temp_units_c;
        stock = ChartStockAxis::temperature(scale_min, scale_max, has_values ? latest : fallback, temp_config);
    } else {
        stock = ChartStockAxis::standard(scale_min, scale_max, has_values ? latest : fallback, stock_config);
    }
    GraphAxisRange axis;
    if (!apply_chart_axis(chart, scale_min, scale_max, axis_limits, unit, vertical_divisions, stock, axis)) {
        return;
    }

    DerivedChart::Zones zones;
    if (DerivedChart::zones(id, displayThresholds.snapshot(), temp_units_c, zones)) {
        GraphZoneTone tones[kMaxGraphZoneBands] = {};
        for (uint8_t i = 0; i < zones.count; ++i) tones[i] = derived_zone_tone(zones.tones[i]);
        if (aqi) {
            ensure_hcho_zone_overlay();
            update_graph_zone_overlay(chart, hcho_graph_zone_overlay_, hcho_graph_zone_bands_, kMaxGraphZoneBands,
                                      zones.bounds, tones, zones.count, axis.y_min_display, axis.y_max_display);
        } else {
            ensure_humidity_zone_overlay();
            update_graph_zone_overlay(chart, rh_graph_zone_overlay_, rh_graph_zone_bands_, kMaxGraphZoneBands,
                                      zones.bounds, tones, zones.count, axis.y_min_display, axis.y_max_display);
        }
    } else {
        LOGE(kTag, "no zones for derived reading %d", static_cast<int>(id));
    }

    char formats[3][24];
    snprintf(formats[0], sizeof(formats[0]), "MIN %s%s", value_format, tag_unit);
    snprintf(formats[1], sizeof(formats[1]), "NOW %s%s", value_format, tag_unit);
    snprintf(formats[2], sizeof(formats[2]), "MAX %s%s", value_format, tag_unit);
    lv_obj_t *&label_min = aqi ? hcho_graph_label_min_ : rh_graph_label_min_;
    lv_obj_t *&label_now = aqi ? hcho_graph_label_now_ : rh_graph_label_now_;
    lv_obj_t *&label_max = aqi ? hcho_graph_label_max_ : rh_graph_label_max_;
    update_graph_stat_overlay_labels(chart, label_min, label_now, label_max, has_values, stats.min_value,
                                     stats.max_value, latest, formats[0], formats[1], formats[2]);
    pin_graph_tags(chart, label_min, label_now, label_max);
    if (aqi) {
        update_hcho_time_labels();
    } else {
        update_humidity_time_labels();
    }

    lv_chart_refresh(chart);
    mark_active_graph_refreshed(info_sensor, range, points);
}
