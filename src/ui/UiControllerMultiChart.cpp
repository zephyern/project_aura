// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

// The multi-sensor chart (charts.multi_enabled, docs/CHARTS_HISTORY.md):
// holding a sensor chart opens a full-screen chart of several sensors at
// once, one Y axis per unit (left and right). LINES opens the list of every
// sensor grouped by unit; tapping a legend chip hides or shows that line.
// 1h, 3h and 24h read the five-minute history in RAM; Month, Year and All
// read every selected line from the SD long-term history in one pass
// (LongChartLoad::loadLines), as the sensor charts' long ranges do.

#include "ui/UiController.h"

#include <math.h>
#include <stdio.h>

#include "config/ChartsSettings.h"
#include "core/InternalRam.h"
#include "core/Logger.h"
#include "drivers/DfrOptionalGasSensor.h"
#include "modules/ChartsHistory.h"
#include "modules/HourlySummary.h"
#include "modules/LongHistory.h"
#include "ui/ChartGestures.h"
#include "ui/ChartHeaderTitle.h"
#include "ui/ChartHeaderView.h"
#include "ui/LvglRelease.h"
#include "ui/UiControllerGraphsShared.h"
#include "ui/UiLocalization.h"
#include "ui/UiOptionalGasProfile.h"
#include "ui/UiText.h"
#include "ui/ui.h"

namespace {

constexpr const char *kTag = "MultiChart";

using Selection = MultiChartSelection::Selection;
using SelAxis = MultiChartSelection::Axis;

constexpr lv_opa_t kHiddenChipOpa = LV_OPA_40;
constexpr lv_coord_t kDotSize = 12;
constexpr lv_coord_t kChipPad = 6;
constexpr lv_coord_t kChipGap = 8;
constexpr lv_coord_t kChipRadius = 8;
constexpr lv_coord_t kRowHeight = 40;
constexpr lv_coord_t kRowPad = 10;
constexpr lv_coord_t kRowRadius = 10;
constexpr lv_coord_t kAxisLabelWidth = 56;
constexpr lv_coord_t kAxisLabelGap = 4;
constexpr size_t kAxisLabelCapacity = 16;

lv_chart_axis_t chartAxis(SelAxis axis) {
    return axis == SelAxis::Left ? LV_CHART_AXIS_PRIMARY_Y : LV_CHART_AXIS_SECONDARY_Y;
}

lv_obj_t *unitLabel(SelAxis axis) {
    return axis == SelAxis::Left ? objects.label_multi_chart_unit_left : objects.label_multi_chart_unit_right;
}

void setHidden(lv_obj_t *obj, bool hidden) {
    if (obj) lv_obj_set_hidden(obj, hidden);
}

void cleanContainer(lv_obj_t *container) {
    if (container && lv_obj_is_valid(container)) lv_obj_clean(container);
}

} // namespace

static_assert(ChartBand::kNoValue == LV_CHART_POINT_NONE, "line gaps use the chart's gap marker");

// How each sensor is drawn, indexed by ChartsHistory::Metric: its colour and
// the same display rules as its own chart.
struct UiController::MultiSeriesStyle {
    uint32_t colour;
    GraphValueTransform transform;
    bool require_non_negative;
};

// Colours: MultiChartPalette (every pair told apart; test_multi_chart_palette).
const UiController::MultiSeriesStyle UiController::kMultiSeriesStyles[ChartsHistory::kMetricCount] = {
    {MultiChartPalette::kColours[0], GraphValueTransform::None, false}, // CO2
    {MultiChartPalette::kColours[1], GraphValueTransform::Temperature, false}, // temperature
    {MultiChartPalette::kColours[2], GraphValueTransform::None, false}, // humidity
    {MultiChartPalette::kColours[3], GraphValueTransform::Pressure, false}, // pressure
    {MultiChartPalette::kColours[4], GraphValueTransform::None, true}, // CO
    {MultiChartPalette::kColours[5], GraphValueTransform::None, false}, // VOC
    {MultiChartPalette::kColours[6], GraphValueTransform::None, false}, // NOx
    {MultiChartPalette::kColours[7], GraphValueTransform::None, false}, // HCHO
    {MultiChartPalette::kColours[8], GraphValueTransform::None, true}, // PM0.5
    {MultiChartPalette::kColours[9], GraphValueTransform::None, true}, // PM1
    {MultiChartPalette::kColours[10], GraphValueTransform::None, true}, // PM2.5
    {MultiChartPalette::kColours[11], GraphValueTransform::None, true}, // PM4
    {MultiChartPalette::kColours[12], GraphValueTransform::None, true}, // PM10
    {MultiChartPalette::kColours[13], GraphValueTransform::None, true}, // optional gas
    {MultiChartPalette::kColours[14], GraphValueTransform::Temperature, false}, // outdoor temperature
};
static_assert(MultiChartPalette::kCount == ChartsHistory::kMetricCount, "one colour per metric");

const UiController::MultiRange UiController::kMultiRanges[] = {
    {&objects_t::btn_multi_chart_range_1h, TEMP_GRAPH_RANGE_1H},
    {&objects_t::btn_multi_chart_range_3h, TEMP_GRAPH_RANGE_3H},
    {&objects_t::btn_multi_chart_range_24h, TEMP_GRAPH_RANGE_24H},
    // Shown only with the long-term history on (sync_multi_chart_controls).
    {&objects_t::btn_multi_chart_range_month, TEMP_GRAPH_RANGE_MONTH},
    {&objects_t::btn_multi_chart_range_year, TEMP_GRAPH_RANGE_YEAR},
    {&objects_t::btn_multi_chart_range_all, TEMP_GRAPH_RANGE_LIFETIME},
};
const size_t UiController::kMultiRangeCount = sizeof(kMultiRanges) / sizeof(kMultiRanges[0]);

lv_obj_t *objects_t::*const UiController::kInfoCharts[] = {
    &objects_t::chart_temp_info,     &objects_t::chart_co2_info,          &objects_t::chart_voc_info,
    &objects_t::chart_optional_gas_info, &objects_t::chart_nox_info,      &objects_t::chart_hcho_info,
    &objects_t::chart_rh_info,       &objects_t::chart_pressure_info,     &objects_t::chart_pm1_10_info,
    &objects_t::chart_pm25_4_graph,  &objects_t::chart_pm05_info,         &objects_t::chart_co_info,
};
const size_t UiController::kInfoChartCount = sizeof(kInfoCharts) / sizeof(kInfoCharts[0]);

bool UiController::multi_chart_enabled() const {
    return storage.config().charts.multi_enabled;
}

bool UiController::info_sensor_metric(InfoSensor sensor, ChartsHistory::Metric &metric) {
    switch (sensor) {
        case INFO_TEMP: metric = ChartsHistory::METRIC_TEMPERATURE; return true;
        case INFO_VOC: metric = ChartsHistory::METRIC_VOC; return true;
        case INFO_NOX: metric = ChartsHistory::METRIC_NOX; return true;
        case INFO_OPTIONAL_GAS: metric = ChartsHistory::METRIC_OPTIONAL_GAS; return true;
        case INFO_HCHO: metric = ChartsHistory::METRIC_HCHO; return true;
        case INFO_CO2: metric = ChartsHistory::METRIC_CO2; return true;
        case INFO_RH: metric = ChartsHistory::METRIC_HUMIDITY; return true;
        case INFO_PM05: metric = ChartsHistory::METRIC_PM05; return true;
        case INFO_PM25: metric = ChartsHistory::METRIC_PM25; return true;
        case INFO_PM4: metric = ChartsHistory::METRIC_PM4; return true;
        case INFO_PM10: metric = ChartsHistory::METRIC_PM10; return true;
        case INFO_PM1: metric = ChartsHistory::METRIC_PM1; return true;
        case INFO_CO: metric = ChartsHistory::METRIC_CO; return true;
        case INFO_PRESSURE_3H:
        case INFO_PRESSURE_24H: metric = ChartsHistory::METRIC_PRESSURE; return true;
        // Derived views (AQI, absolute humidity, mixing ratio, dew point) have
        // no history series of their own.
        case INFO_NONE:
        case INFO_AQI:
        case INFO_AH:
        case INFO_MR:
        case INFO_DP: return false;
    }
    return false;
}

const char *UiController::multi_series_name(int metric) const {
    switch (metric) {
        case ChartsHistory::METRIC_CO2: return "CO2";
        case ChartsHistory::METRIC_TEMPERATURE: return UiText::SensorInfoTitleTemperature();
        case ChartsHistory::METRIC_HUMIDITY: return UiText::SensorInfoTitleRh();
        case ChartsHistory::METRIC_PRESSURE: return UiText::LabelPressureTitle();
        case ChartsHistory::METRIC_CO: return "CO";
        case ChartsHistory::METRIC_VOC: return "VOC";
        case ChartsHistory::METRIC_NOX: return "NOx";
        case ChartsHistory::METRIC_HCHO: return UiText::SensorInfoTitleFormaldehyde();
        case ChartsHistory::METRIC_PM05: return "PM0.5";
        case ChartsHistory::METRIC_PM1: return "PM1";
        case ChartsHistory::METRIC_PM25: return "PM2.5";
        case ChartsHistory::METRIC_PM4: return "PM4";
        case ChartsHistory::METRIC_PM10: return "PM10";
        case ChartsHistory::METRIC_OPTIONAL_GAS: {
            using OptionalGasType = DfrOptionalGasSensor::OptionalGasType;
            return UiOptionalGasProfile::forType(static_cast<OptionalGasType>(currentData.optional_gas_type)).label;
        }
        // The temperature chart's legend name for the same line.
        case ChartsHistory::METRIC_OUTDOOR_TEMP: return UiText::LabelTempOutdoor();
    }
    LOGE(kTag, "no name for chart series %d", metric);
    return "";
}

const char *UiController::multi_series_unit(int metric) const {
    switch (metric) {
        case ChartsHistory::METRIC_CO2:
        case ChartsHistory::METRIC_CO: return "ppm";
        case ChartsHistory::METRIC_TEMPERATURE:
        case ChartsHistory::METRIC_OUTDOOR_TEMP: return temp_units_c ? UiText::UnitC() : UiText::UnitF();
        case ChartsHistory::METRIC_HUMIDITY: return "%";
        case ChartsHistory::METRIC_PRESSURE: return pressure_display_unit();
        case ChartsHistory::METRIC_VOC:
        case ChartsHistory::METRIC_NOX: return UiText::UnitIndex();
        case ChartsHistory::METRIC_HCHO: return "ppb";
        case ChartsHistory::METRIC_PM05: return "#/cm3";
        case ChartsHistory::METRIC_PM1:
        case ChartsHistory::METRIC_PM25:
        case ChartsHistory::METRIC_PM4:
        case ChartsHistory::METRIC_PM10: return "ug/m3";
        case ChartsHistory::METRIC_OPTIONAL_GAS: {
            using OptionalGasType = DfrOptionalGasSensor::OptionalGasType;
            return UiOptionalGasProfile::forType(static_cast<OptionalGasType>(currentData.optional_gas_type)).unit;
        }
    }
    LOGE(kTag, "no unit for chart series %d", metric);
    return "";
}

bool UiController::ensure_multi_selection() {
    using OptionalGasType = DfrOptionalGasSensor::OptionalGasType;
    const char *gas_unit =
        DfrOptionalGasSensor::unitForType(static_cast<OptionalGasType>(currentData.optional_gas_type));
    // The outdoor temperature is listed while weather is on, as the
    // temperature chart draws it (docs/WEATHER.md).
    const bool outdoor = temp_split_on_;
    if (multi_selection_ready_ && gas_unit == multi_gas_unit_ && outdoor == multi_outdoor_listed_) return true;
    // A different optional gas can change its unit group, and the list
    // changes with weather on or off, so the selection starts again.
    MultiChartSelection::Series series[MultiChartSelection::kMaxSeries];
    size_t count = 0;
    if (!MultiChartSelection::sensorSeries(gas_unit, outdoor, series, MultiChartSelection::kMaxSeries, count) ||
        !multi_selection_.init(series, count)) {
        LOGE(kTag, "cannot build the sensor series list");
        multi_selection_ready_ = false;
        return false;
    }
    multi_selection_ready_ = true;
    multi_gas_unit_ = gas_unit;
    multi_outdoor_listed_ = outdoor;
    release_multi_long();
    return true;
}

void UiController::on_info_chart_long_press(lv_event_t *e) {
    if (lv_event_get_code(e) != ChartGestures::kHoldEvent) return;
    apply_chart_hold_hint(chart_hold_hint_.dismiss(), nullptr);
    if (!multi_chart_enabled()) return;
    if (!ensure_multi_selection()) return;
    ChartsHistory::Metric metric = ChartsHistory::METRIC_COUNT;
    if (info_sensor_metric(info_sensor, metric)) {
        open_multi_chart(metric);
        return;
    }
    // A derived view: open with the lines already chosen.
    multi_third_unit_ = false;
    pending_screen_id = SCREEN_ID_PAGE_MULTI_CHART;
}

void UiController::on_info_chart_tap(lv_event_t *e) {
    if (lv_event_get_code(e) != ChartGestures::kTapEvent) return;
    apply_chart_hold_hint(chart_hold_hint_.tap(multi_chart_enabled(), millis()), lv_event_get_current_target_obj(e));
}

void UiController::tick_chart_hold_hint(uint32_t now_ms) {
    apply_chart_hold_hint(chart_hold_hint_.tick(multi_chart_enabled(), now_ms), nullptr);
}

namespace {

// Where the hold hint starts looking for a free spot: 6 px under the plot's
// top, as before.
constexpr int32_t kHoldHintTopPx = 6;

} // namespace

void UiController::apply_chart_hold_hint(ChartHoldHint::Action action, lv_obj_t *chart) {
    const bool label_valid = chart_hold_hint_label_ && lv_obj_is_valid(chart_hold_hint_label_);
    if (action == ChartHoldHint::Action::Hide) {
        if (label_valid) lv_obj_add_flag(chart_hold_hint_label_, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    if (action != ChartHoldHint::Action::Show) return;
    if (!chart) {
        LOGE(kTag, "hold hint shown without a chart");
        return;
    }
    if (!label_valid) {
        chart_hold_hint_label_ = create_graph_tag(chart);
    } else if (lv_obj_get_parent(chart_hold_hint_label_) != chart) {
        lv_obj_set_parent(chart_hold_hint_label_, chart);
    }
    style_graph_stat_overlays(chart, chart_hold_hint_label_, nullptr, nullptr);
    lv_obj_set_style_text_font(chart_hold_hint_label_, UiLocalization::bodyFont14(ui_language),
                               LV_PART_MAIN | LV_STATE_DEFAULT);
    safe_label_set_text(chart_hold_hint_label_, UiText::MsgChartHoldToCompare());
    if (!chart_axis_enabled()) {
        // Value scale off: top middle, between the corner NOW and MAX tags and
        // clear of the two-line chart's legend in the bottom-right corner.
        lv_obj_align(chart_hold_hint_label_, LV_ALIGN_TOP_MID, 0, kHoldHintTopPx);
        lv_obj_clear_flag(chart_hold_hint_label_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(chart_hold_hint_label_);
        return;
    }
    // The free spot nearest the top middle, clear of the lines, the tags and
    // the legend; tags pinned while it shows keep clear of it in turn
    // (ChartAxisView::pinTags).
    switch (ChartAxisView::placeClear(chart, chart_hold_hint_label_, kHoldHintTopPx)) {
        case ChartAxisView::PinResult::Pinned:
            return;
        case ChartAxisView::PinResult::NoRoom:
            LOGE(kTag, "hold hint not shown: no free spot on the chart");
            return;
        case ChartAxisView::PinResult::Shifted:
            LOGE(kTag, "hold hint not shown: a line is drawn from a start point other than 0");
            return;
        case ChartAxisView::PinResult::NoValues:
        case ChartAxisView::PinResult::BadInput:
            LOGE(kTag, "hold hint not shown: the chart or its lines cannot be read");
            return;
    }
}

void UiController::open_multi_chart(ChartsHistory::Metric metric) {
    multi_third_unit_ = false;
    for (size_t i = 0; i < multi_selection_.seriesCount(); ++i) {
        if (multi_selection_.series(i).id != metric) continue;
        if (!multi_selection_.selected(i)) {
            // Two other units already on: the chart opens on them and the
            // lines list explains why this one was not added.
            if (multi_selection_.toggle(i) == MultiChartSelection::Toggle::ThirdUnit) {
                multi_third_unit_ = true;
                multi_lines_open_ = true;
            }
        } else {
            multi_selection_.setHidden(i, false);
        }
        break;
    }
    pending_screen_id = SCREEN_ID_PAGE_MULTI_CHART;
}

void UiController::enter_multi_chart() {
    if (!ensure_multi_selection()) {
        pending_screen_id = SCREEN_ID_PAGE_SENSORS_INFO;
        return;
    }
    multi_drawn_ = MultiChartDrawn{};
    multi_dirty_ = true;
    LongRange range = LongRange::Month;
    if (long_range_of(multi_range_, range)) {
        if (long_ranges_enabled()) {
            open_period_navigator(range);
        } else {
            multi_range_ = TEMP_GRAPH_RANGE_3H;
        }
    }
    update_multi_chart_texts();
    rebuild_multi_chart_lists();
    sync_multi_chart_controls();
    data_dirty = true;
}

void UiController::release_multi_chart_runtime_objects() {
    for (size_t a = 0; a < kMultiAxisCount; ++a) {
        release_lvgl_obj_array(multi_axis_labels_[a], kMultiAxisLabelCount);
    }
    release_lvgl_obj_array(multi_time_labels_, sizeof(multi_time_labels_) / sizeof(multi_time_labels_[0]));
    cleanContainer(objects.container_multi_chart_legend);
    cleanContainer(objects.container_multi_chart_lines);
    multi_lines_open_ = false;
    multi_third_unit_ = false;
    multi_drawn_ = MultiChartDrawn{};
    multi_samples_.clear();
    multi_samples_.shrink_to_fit();
    multi_values_.clear();
    multi_values_.shrink_to_fit();
    release_multi_long();
    // Children of the screen, deleted with it.
    multi_long_message_ = nullptr;
    multi_period_title_ = nullptr;
}

void UiController::release_multi_long() {
    multi_long_.lines.lines.clear();
    multi_long_.lines.lines.shrink_to_fit();
    multi_long_ = MultiLongCache{};
}

void UiController::on_multi_chart_back(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    restore_sensor_info_selection();
    pending_screen_id = SCREEN_ID_PAGE_SENSORS_INFO;
}

void UiController::on_multi_chart_range(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    multi_range_ = static_cast<TempGraphRange>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(e)));
    LongRange range = LongRange::Month;
    if (long_range_of(multi_range_, range)) {
        // Back to the window holding today, as on the sensor charts.
        open_period_navigator(range);
    } else {
        release_multi_long();
    }
    multi_dirty_ = true;
    sync_multi_chart_controls();
    update_multi_chart();
}

void UiController::on_multi_chart_lines(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    multi_lines_open_ = !multi_lines_open_;
    multi_third_unit_ = false;
    multi_dirty_ = true;
    rebuild_multi_chart_lists();
    sync_multi_chart_controls();
    update_multi_chart();
}

void UiController::on_multi_chart_row(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    const size_t index = reinterpret_cast<uintptr_t>(lv_event_get_user_data(e));
    switch (multi_selection_.toggle(index)) {
        case MultiChartSelection::Toggle::Added:
        case MultiChartSelection::Toggle::Removed:
            multi_third_unit_ = false;
            multi_dirty_ = true;
            break;
        case MultiChartSelection::Toggle::ThirdUnit:
            multi_third_unit_ = true;
            break;
        case MultiChartSelection::Toggle::UnknownSeries:
            LOGE(kTag, "unknown series row %u", static_cast<unsigned>(index));
            return;
    }
    rebuild_multi_chart_lists();
    sync_multi_chart_controls();
}

void UiController::on_multi_chart_chip(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    const size_t index = reinterpret_cast<uintptr_t>(lv_event_get_user_data(e));
    if (!multi_selection_.setHidden(index, multi_selection_.visible(index))) {
        LOGE(kTag, "legend chip for unselected series %u", static_cast<unsigned>(index));
        return;
    }
    multi_dirty_ = true;
    rebuild_multi_chart_lists();
    sync_multi_chart_controls();
    update_multi_chart();
}

lv_obj_t *UiController::add_multi_series_chip(lv_obj_t *parent, size_t index, lv_event_cb_t cb) {
    const int metric = multi_selection_.series(index).id;
    const lv_font_t *font = UiLocalization::bodyFont14(ui_language);
    lv_obj_t *chip = lv_obj_create(parent);
    lv_obj_remove_style_all(chip);
    lv_obj_set_size(chip, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(chip, kChipPad, LV_PART_MAIN);
    lv_obj_set_style_pad_column(chip, kChipGap, LV_PART_MAIN);
    lv_obj_set_style_radius(chip, kChipRadius, LV_PART_MAIN);
    lv_obj_set_flex_flow(chip, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(chip, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_clickable(chip, true);
    lv_obj_set_scrollable(chip, false);
    lv_obj_add_event_cb(chip, cb, LV_EVENT_CLICKED, reinterpret_cast<void *>(static_cast<uintptr_t>(index)));

    lv_obj_t *dot = lv_obj_create(chip);
    lv_obj_remove_style_all(dot);
    lv_obj_set_size(dot, kDotSize, kDotSize);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(dot, lv_color_hex(kMultiSeriesStyles[metric].colour), LV_PART_MAIN);
    lv_obj_set_clickable(dot, false);

    lv_obj_t *name = lv_label_create(chip);
    lv_obj_set_style_text_font(name, font, LV_PART_MAIN);
    lv_obj_set_style_text_color(name, active_text_color(), LV_PART_MAIN);
    lv_label_set_text(name, multi_series_name(metric));
    return chip;
}

void UiController::rebuild_multi_chart_lists() {
    lv_obj_t *legend = objects.container_multi_chart_legend;
    lv_obj_t *lines = objects.container_multi_chart_lines;
    if (!legend || !lines) return;
    cleanContainer(legend);
    cleanContainer(lines);

    if (!multi_lines_open_) {
        for (size_t i = 0; i < multi_selection_.seriesCount(); ++i) {
            if (!multi_selection_.selected(i)) continue;
            lv_obj_t *chip = add_multi_series_chip(legend, i, &UiController::on_multi_chart_chip_event_cb);
            if (!multi_selection_.visible(i)) lv_obj_set_style_opa(chip, kHiddenChipOpa, LV_PART_MAIN);
        }
        return;
    }

    // Every sensor, grouped under its unit, the unit beside each name.
    const lv_font_t *font = UiLocalization::bodyFont18(ui_language);
    const lv_color_t text = active_text_color();
    for (size_t g = 0; g < multi_selection_.groupCount(); ++g) {
        bool header_done = false;
        for (size_t i = 0; i < multi_selection_.seriesCount(); ++i) {
            if (multi_selection_.groupOf(i) != g) continue;
            const int metric = multi_selection_.series(i).id;
            if (!header_done) {
                lv_obj_t *header = lv_label_create(lines);
                lv_obj_set_style_text_font(header, font, LV_PART_MAIN);
                lv_obj_set_style_text_color(header, color_card_border(), LV_PART_MAIN);
                lv_label_set_text(header, multi_series_unit(metric));
                header_done = true;
            }
            lv_obj_t *row = add_multi_series_chip(lines, i, &UiController::on_multi_chart_row_event_cb);
            lv_obj_set_size(row, lv_pct(100), kRowHeight);
            lv_obj_set_style_pad_hor(row, kRowPad, LV_PART_MAIN);
            lv_obj_set_style_radius(row, kRowRadius, LV_PART_MAIN);
            lv_obj_set_style_border_width(row, 1, LV_PART_MAIN);
            lv_obj_set_style_border_color(row, color_card_border(), LV_PART_MAIN);
            apply_toggle_style(row);
            lv_obj_set_state(row, LV_STATE_CHECKED, multi_selection_.selected(i));
            lv_obj_t *name = lv_obj_get_child(row, 1);
            if (name) {
                lv_obj_set_style_text_font(name, font, LV_PART_MAIN);
                lv_obj_set_flex_grow(name, 1);
            }
            lv_obj_t *unit = lv_label_create(row);
            lv_obj_set_style_text_font(unit, font, LV_PART_MAIN);
            lv_obj_set_style_text_color(unit, text, LV_PART_MAIN);
            lv_label_set_text(unit, multi_series_unit(metric));
        }
    }
}

void UiController::sync_multi_chart_controls() {
    // Month, Year and All follow the long-term history setting, as on the
    // sensor charts; turned off while on show, the chart goes back to 3h.
    const bool long_enabled = long_ranges_enabled();
    LongRange long_range = LongRange::Month;
    if (!long_enabled && long_range_of(multi_range_, long_range)) {
        multi_range_ = TEMP_GRAPH_RANGE_3H;
        release_multi_long();
        multi_dirty_ = true;
    }
    for (size_t i = 0; i < kMultiRangeCount; ++i) {
        lv_obj_t *btn = objects.*kMultiRanges[i].button;
        if (!btn) continue;
        lv_obj_set_state(btn, LV_STATE_CHECKED, kMultiRanges[i].range == multi_range_);
        if (long_range_of(kMultiRanges[i].range, long_range)) setHidden(btn, !long_enabled);
    }
    if (objects.btn_multi_chart_lines) lv_obj_set_state(objects.btn_multi_chart_lines, LV_STATE_CHECKED, multi_lines_open_);

    bool any_selected = false;
    for (size_t i = 0; i < multi_selection_.seriesCount(); ++i) any_selected |= multi_selection_.selected(i);

    setHidden(objects.container_multi_chart_lines, !multi_lines_open_);
    setHidden(objects.container_multi_chart_legend, multi_lines_open_);
    setHidden(objects.chart_multi_chart, multi_lines_open_);
    setHidden(objects.label_multi_chart_unit_left, multi_lines_open_);
    setHidden(objects.label_multi_chart_unit_right, multi_lines_open_);
    sync_multi_period_row();
    if (multi_lines_open_) {
        for (size_t a = 0; a < kMultiAxisCount; ++a) {
            release_lvgl_obj_array(multi_axis_labels_[a], kMultiAxisLabelCount);
        }
        release_lvgl_obj_array(multi_time_labels_, sizeof(multi_time_labels_) / sizeof(multi_time_labels_[0]));
        if (multi_long_message_ && lv_obj_is_valid(multi_long_message_)) {
            lv_obj_add_flag(multi_long_message_, LV_OBJ_FLAG_HIDDEN);
        }
    }

    const char *message = nullptr;
    if (multi_lines_open_ && multi_third_unit_) {
        message = UiText::MsgMultiChartThirdUnit();
    } else if (!multi_lines_open_ && !any_selected) {
        message = UiText::MsgMultiChartEmpty();
    }
    if (objects.label_multi_chart_message) {
        safe_label_set_text(objects.label_multi_chart_message, message ? message : "");
        lv_obj_set_style_text_font(objects.label_multi_chart_message, UiLocalization::bodyFont14(ui_language),
                                   LV_PART_MAIN);
        setHidden(objects.label_multi_chart_message, message == nullptr);
        if (message) lv_obj_move_foreground(objects.label_multi_chart_message);
    }
}

void UiController::update_multi_chart_texts() {
    safe_label_set_text(objects.label_multi_chart_title, UiText::LabelMultiChartTitle());
    safe_label_set_text(objects.label_btn_multi_chart_lines, UiText::LabelMultiChartLines());
    safe_label_set_text(objects.label_btn_multi_chart_back, UiText::LabelDiagBack());
    const struct {
        lv_obj_t *label;
        TempGraphRange range;
    } long_labels[] = {{objects.label_btn_multi_chart_range_month, TEMP_GRAPH_RANGE_MONTH},
                       {objects.label_btn_multi_chart_range_year, TEMP_GRAPH_RANGE_YEAR},
                       {objects.label_btn_multi_chart_range_all, TEMP_GRAPH_RANGE_LIFETIME}};
    for (const auto &entry : long_labels) {
        const char *text = graph_range_text(entry.range);
        if (entry.label && text) safe_label_set_text_static(entry.label, text);
    }
    if (current_screen_id == SCREEN_ID_PAGE_MULTI_CHART && multi_selection_ready_) {
        // Series names and the messages follow the language too.
        rebuild_multi_chart_lists();
        sync_multi_chart_controls();
        multi_dirty_ = true;
    }
}

void UiController::update_multi_chart() {
    if (current_screen_id != SCREEN_ID_PAGE_MULTI_CHART) return;
    if (!multi_chart_enabled()) {
        // Turned off from the dashboard while showing.
        restore_sensor_info_selection();
        pending_screen_id = SCREEN_ID_PAGE_SENSORS_INFO;
        return;
    }
    if (!multi_selection_ready_) return;
    if (multi_outdoor_listed_ != temp_split_on_) {
        // Weather turned on or off while on show: the list changes.
        if (!ensure_multi_selection()) return;
        multi_dirty_ = true;
        rebuild_multi_chart_lists();
        sync_multi_chart_controls();
    }
    LongRange long_range = LongRange::Month;
    if (!long_ranges_enabled() && long_range_of(multi_range_, long_range)) sync_multi_chart_controls();
    if (multi_lines_open_) return;
    MultiChartDrawn now;
    now.valid = true;
    now.count = chartsHistory.count();
    ChartsHistory::Entry latest;
    if (now.count > 0 && chartsHistory.entryFromOldest(static_cast<uint16_t>(now.count - 1), latest)) {
        now.latest_epoch = latest.start_epoch;
    }
    now.theme = active_graph_theme_signature();
    now.units_c = temp_units_c;
    if (!multi_dirty_ && multi_drawn_.valid && multi_drawn_.count == now.count &&
        multi_drawn_.latest_epoch == now.latest_epoch && multi_drawn_.theme == now.theme &&
        multi_drawn_.units_c == now.units_c) {
        return;
    }
    draw_multi_chart();
    multi_drawn_ = now;
    multi_dirty_ = false;
}

UiController::MultiAxisFit UiController::fit_multi_axis(SelAxis axis, uint16_t points) {
    MultiAxisFit fit;
    bool any = false;
    float low = 0.0f;
    float high = 0.0f;
    for (size_t i = 0; i < multi_selection_.seriesCount(); ++i) {
        SelAxis on = SelAxis::Left;
        if (!multi_selection_.visible(i) || !multi_selection_.axisOf(i, on) || on != axis) continue;
        const int metric = multi_selection_.series(i).id;
        const MultiSeriesStyle &style = kMultiSeriesStyles[metric];
        const ChartPlot::Sample *samples = multi_series_samples(i, points);
        if (!samples) continue;
        multi_values_.resize(points);
        // The line alone sets the scale: the multi chart draws no band.
        const ChartPlot::Stats stats = ChartPlot::plotLine(
            samples, points, graph_plot_options(1.0f, style.require_non_negative, style.transform),
            multi_values_.data());
        if (!stats.has_values) continue;
        low = any ? fminf(low, stats.scale_min) : stats.scale_min;
        high = any ? fmaxf(high, stats.scale_max) : stats.scale_max;
        any = true;
    }
    if (!any) return fit;
    if (!MultiChartAxis::fit(low, high, fit.axis)) {
        LOGE(kTag, "no axis for %f..%f", static_cast<double>(low), static_cast<double>(high));
        return fit;
    }
    fit.valid = true;
    return fit;
}

void UiController::plot_multi_axis(SelAxis axis, const MultiAxisFit &fit, uint16_t points) {
    lv_obj_t *chart = objects.chart_multi_chart;
    if (!fit.valid) return;
    lv_chart_set_range(chart, chartAxis(axis), static_cast<int32_t>(lroundf(fit.axis.min * fit.axis.scale)),
                       static_cast<int32_t>(lroundf(fit.axis.max() * fit.axis.scale)));
    for (size_t i = 0; i < multi_selection_.seriesCount(); ++i) {
        SelAxis on = SelAxis::Left;
        if (!multi_selection_.visible(i) || !multi_selection_.axisOf(i, on) || on != axis) continue;
        const int metric = multi_selection_.series(i).id;
        const MultiSeriesStyle &style = kMultiSeriesStyles[metric];
        lv_chart_series_t *series = lv_chart_add_series(chart, lv_color_hex(style.colour), chartAxis(axis));
        if (!series) {
            LOGE(kTag, "no memory for chart series %d", metric);
            return;
        }
        const ChartPlot::Sample *samples = multi_series_samples(i, points);
        if (!samples) {
            // No data in this window: the line stays empty.
            for (uint16_t p = 0; p < points; ++p) lv_chart_set_value_by_id(chart, series, p, LV_CHART_POINT_NONE);
            continue;
        }
        multi_values_.resize(points);
        ChartPlot::plotLine(samples, points,
                            graph_plot_options(fit.axis.scale, style.require_non_negative, style.transform),
                            multi_values_.data());
        for (uint16_t p = 0; p < points; ++p) {
            lv_chart_set_value_by_id(chart, series, p, multi_values_[p]);
        }
    }
}

void UiController::place_multi_axis_labels(SelAxis axis, const MultiAxisFit &fit) {
    lv_obj_t *chart = objects.chart_multi_chart;
    lv_obj_t *card = objects.card_multi_chart;
    lv_obj_t **labels = multi_axis_labels_[static_cast<size_t>(axis)];
    const char *unit = multi_selection_.axisUnit(axis);
    lv_obj_t *unit_label = unitLabel(axis);
    if (unit_label) {
        // The axis unit as shown (°F, inHg, ...), from the axis' first series.
        const char *shown = "";
        for (size_t i = 0; unit && i < multi_selection_.seriesCount(); ++i) {
            SelAxis on = SelAxis::Left;
            if (multi_selection_.axisOf(i, on) && on == axis) {
                shown = multi_series_unit(multi_selection_.series(i).id);
                break;
            }
        }
        safe_label_set_text(unit_label, shown);
    }
    if (!fit.valid) {
        release_lvgl_obj_array(labels, kMultiAxisLabelCount);
        return;
    }
    lv_obj_update_layout(chart);
    const lv_coord_t chart_x = lv_obj_get_x(chart);
    const lv_coord_t chart_y = lv_obj_get_y(chart);
    const lv_coord_t chart_w = lv_obj_get_width(chart);
    const lv_coord_t chart_h = lv_obj_get_height(chart);
    const bool left = axis == SelAxis::Left;
    char buf[kAxisLabelCapacity];
    for (uint8_t i = 0; i < kMultiAxisLabelCount; ++i) {
        lv_obj_t *&label = labels[i];
        if (!label || !lv_obj_is_valid(label)) {
            label = lv_label_create(card);
            lv_obj_set_width(label, kAxisLabelWidth);
            lv_obj_set_style_text_font(label, &ui_font_jet_reg_14, LV_PART_MAIN);
            lv_obj_set_style_text_align(label, left ? LV_TEXT_ALIGN_RIGHT : LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
        }
        lv_obj_set_style_text_color(label, active_text_color(), LV_PART_MAIN);
        const float value = fit.axis.min + fit.axis.step * static_cast<float>(i);
        snprintf(buf, sizeof(buf), "%.*f", static_cast<int>(fit.axis.decimals), static_cast<double>(value));
        lv_label_set_text(label, buf);
        lv_obj_update_layout(label);
        const lv_coord_t y = chart_y + (chart_h * (MultiChartAxis::kDivisions - i)) / MultiChartAxis::kDivisions -
                             lv_obj_get_height(label) / 2;
        const lv_coord_t x = left ? chart_x - kAxisLabelGap - kAxisLabelWidth : chart_x + chart_w + kAxisLabelGap;
        lv_obj_set_pos(label, x, y);
    }
}

void UiController::draw_multi_chart() {
    lv_obj_t *chart = objects.chart_multi_chart;
    if (!chart || !objects.card_multi_chart) return;
    LongRange long_range = LongRange::Month;
    const bool is_long = long_range_of(multi_range_, long_range);
    uint16_t points = 0;
    const char *message = nullptr;
    chart_axis_ = ChartAxis{};
    if (!is_long) {
        points = graph_points_for_range(multi_range_);
    } else {
        chart_axis_.kind = long_range_ticks(long_range);
        const PeriodChartStatus status = load_multi_long(long_range);
        switch (status) {
            case PeriodChartStatus::Ready:
            case PeriodChartStatus::Busy:
                // Busy: a web operation holds the history for a moment; keep
                // what was loaded for this window, otherwise try again on the
                // next refresh.
                break;
            case PeriodChartStatus::ClockNotSet: message = UiText::MsgChartClockNotSet(); break;
            case PeriodChartStatus::HistoryOff: message = UiText::MsgChartHistoryOff(); break;
            case PeriodChartStatus::NoCard: message = UiText::MsgStorageNoCard(); break;
            case PeriodChartStatus::Unreadable: message = UiText::MsgChartHistoryUnreadable(); break;
        }
        const PeriodNav &nav = period_navs_[static_cast<size_t>(long_range)];
        const bool usable = message == nullptr && multi_long_.loaded && multi_long_.range == long_range &&
                            multi_long_.period == nav.nav.current;
        if (usable && multi_long_.lines.grid.slot_count >= 2U && multi_long_.lines.grid.slot_count <= UINT16_MAX) {
            points = static_cast<uint16_t>(multi_long_.lines.grid.slot_count);
            chart_axis_.valid = true;
            chart_axis_.first = LongChartSeries::slotMiddle(multi_long_.lines.grid, 0);
            chart_axis_.last = LongChartSeries::slotMiddle(multi_long_.lines.grid, points - 1U);
        }
    }
    apply_standard_info_chart_theme(chart, MultiChartAxis::kDivisions + 1,
                                    graph_vertical_divisions_for_range(multi_range_));
    for (lv_chart_series_t *s = lv_chart_get_series_next(chart, nullptr); s;
         s = lv_chart_get_series_next(chart, nullptr)) {
        lv_chart_remove_series(chart, s);
    }
    show_multi_long_message(message);
    if (points < 2U) {
        // Nothing to draw (a message says why, or the history is busy before
        // the first read): no axes, no time labels.
        lv_chart_set_point_count(chart, 2);
        for (size_t a = 0; a < kMultiAxisCount; ++a) {
            release_lvgl_obj_array(multi_axis_labels_[a], kMultiAxisLabelCount);
        }
        for (lv_obj_t *label : multi_time_labels_) {
            if (label && lv_obj_is_valid(label)) safe_label_set_text(label, "");
        }
        lv_chart_refresh(chart);
        return;
    }
    lv_chart_set_point_count(chart, points);
    for (const SelAxis axis : {SelAxis::Left, SelAxis::Right}) {
        const MultiAxisFit fit = fit_multi_axis(axis, points);
        plot_multi_axis(axis, fit, points);
        place_multi_axis_labels(axis, fit);
    }
    update_graph_time_labels(objects.card_multi_chart, chart, multi_time_labels_,
                             sizeof(multi_time_labels_) / sizeof(multi_time_labels_[0]), points);
    lv_chart_refresh(chart);
}

const ChartPlot::Sample *UiController::multi_series_samples(size_t index, uint16_t points) {
    const int metric = multi_selection_.series(index).id;
    LongRange long_range = LongRange::Month;
    if (!long_range_of(multi_range_, long_range)) {
        read_recent_samples(static_cast<ChartsHistory::Metric>(metric), points, multi_samples_);
        return multi_samples_.data();
    }
    for (size_t k = 0; k < multi_long_.count && k < multi_long_.lines.lines.size(); ++k) {
        if (multi_long_.metrics[k] != metric) continue;
        const PsramAlloc::Vector<ChartPlot::Sample> &line = multi_long_.lines.lines[k];
        if (line.size() != points) {
            LOGE(kTag, "line %d has %u points, the chart %u", metric, static_cast<unsigned>(line.size()),
                 static_cast<unsigned>(points));
            return nullptr;
        }
        return line.data();
    }
    return nullptr;
}

UiController::PeriodChartStatus UiController::load_multi_long(LongRange range) {
    const LongChartLoad::Range load = long_range_load(range);
    const PeriodNav &nav = period_navs_[static_cast<size_t>(range)];
    if (!nav.valid) return PeriodChartStatus::ClockNotSet;
    LongChartSeries::Layout layout;
    if (!period_layout(range, layout)) {
        LOGE(kTag, "no time span for %s %ld", LongChartLoad::name(load), static_cast<long>(nav.nav.current));
        return PeriodChartStatus::Unreadable;
    }
    // Every selected line, shown or hidden, so a legend chip never reads
    // the card again; each with its source as its own chart reads it.
    LongChartLoad::Metric metrics[MultiChartSelection::kMaxSeries];
    size_t count = 0;
    for (size_t i = 0; i < multi_selection_.seriesCount() && count < MultiChartSelection::kMaxSeries; ++i) {
        if (!multi_selection_.selected(i)) continue;
        const ChartsHistory::Metric metric = static_cast<ChartsHistory::Metric>(multi_selection_.series(i).id);
        const bool has_source = ChartsHistory::metricHasSource(metric);
        metrics[count++] = LongChartLoad::Metric{metric, has_source, has_source ? chartsHistory.chartSource(metric)
                                                                                : static_cast<uint8_t>(0)};
    }
    if (count == 0) {
        release_multi_long();
        return PeriodChartStatus::Ready;
    }
    const time_t now = time(nullptr);
    const uint32_t hour = (now >= static_cast<time_t>(layout.start) && now < static_cast<time_t>(layout.end))
        ? static_cast<uint32_t>(now / HourlySummary::kHourSeconds)
        : 0U;
    bool same = multi_long_.loaded && multi_long_.range == range && multi_long_.period == nav.nav.current &&
                multi_long_.start == layout.start && multi_long_.hour == hour && multi_long_.count == count;
    for (size_t k = 0; same && k < count; ++k) {
        same = multi_long_.metrics[k] == metrics[k].id && multi_long_.sources[k] == metrics[k].source;
    }
    if (same) return PeriodChartStatus::Ready;

    // The old lines go first, so the read never holds two sets.
    const bool keep_for_busy = multi_long_.loaded && multi_long_.range == range &&
                               multi_long_.period == nav.nav.current;
    LongChartLoad::Lines lines;
    const InternalRam::Snapshot ram_before = InternalRam::read();
    const LongChartLoad::Status status = LongChartLoad::loadLines(load, longHistory,
                                                                  LongHistory::ChartCaller::MainLoop, layout, metrics,
                                                                  count, lines);
    InternalRam::logChange("MultiChart", LongChartLoad::name(load), ram_before, InternalRam::read());
    switch (status) {
        case LongChartLoad::Status::Ready:
            break;
        case LongChartLoad::Status::Busy:
            if (!keep_for_busy) release_multi_long();
            return PeriodChartStatus::Busy;
        case LongChartLoad::Status::HistoryOff:
            release_multi_long();
            return PeriodChartStatus::HistoryOff;
        case LongChartLoad::Status::NoCard:
            release_multi_long();
            return PeriodChartStatus::NoCard;
        case LongChartLoad::Status::Unreadable:
            release_multi_long();
            return PeriodChartStatus::Unreadable;
    }
    release_multi_long();
    multi_long_.lines = std::move(lines);
    multi_long_.loaded = true;
    multi_long_.range = range;
    multi_long_.period = nav.nav.current;
    multi_long_.start = layout.start;
    multi_long_.hour = hour;
    multi_long_.count = count;
    for (size_t k = 0; k < count; ++k) {
        multi_long_.metrics[k] = metrics[k].id;
        multi_long_.sources[k] = metrics[k].source;
    }
    return PeriodChartStatus::Ready;
}

void UiController::show_multi_long_message(const char *text) {
    lv_obj_t *chart = objects.chart_multi_chart;
    lv_obj_t *card = objects.card_multi_chart;
    const bool valid = multi_long_message_ && lv_obj_is_valid(multi_long_message_);
    if (!text) {
        if (valid) lv_obj_add_flag(multi_long_message_, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    if (!chart || !card) return;
    if (!valid) {
        multi_long_message_ = lv_label_create(card);
        lv_obj_clear_flag(multi_long_message_,
                          static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
        lv_obj_set_style_text_align(multi_long_message_, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
        lv_label_set_long_mode(multi_long_message_, LV_LABEL_LONG_MODE_WRAP);
    }
    lv_obj_set_width(multi_long_message_, lv_obj_get_width(chart));
    lv_obj_set_style_text_font(multi_long_message_, UiLocalization::bodyFont18(ui_language), LV_PART_MAIN);
    lv_obj_set_style_text_color(multi_long_message_, active_text_color(), LV_PART_MAIN);
    safe_label_set_text(multi_long_message_, text);
    lv_obj_align_to(multi_long_message_, chart, LV_ALIGN_CENTER, 0, 0);
    lv_obj_clear_flag(multi_long_message_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(multi_long_message_);
}

void UiController::sync_multi_period_row() {
    lv_obj_t *row = objects.container_multi_chart_period;
    lv_obj_t *prev = objects.btn_multi_chart_period_prev;
    lv_obj_t *next = objects.btn_multi_chart_period_next;
    if (!row || !prev || !next) return;
    LongRange range = LongRange::Month;
    // Month and Year name their window between ‹ ›; All has no periods.
    if (multi_lines_open_ || !long_range_of(multi_range_, range) || !long_range_has_periods(range)) {
        setHidden(row, true);
        return;
    }
    const PeriodNav &nav = period_navs_[static_cast<size_t>(range)];
    ChartHeaderTitle::Text text;
    const bool has_text = period_title(range, text);
    setHidden(row, false);
    lv_obj_update_layout(row);
    const ChartHeaderView::Span whole{0, lv_obj_get_content_width(row)};
    const ChartHeaderView::Span span = ChartHeaderView::placeArrows(prev, next, whole);
    setHidden(prev, !nav.valid || !ChartPeriod::canStep(nav.nav, ChartPeriod::Step::Back));
    setHidden(next, !nav.valid || !ChartPeriod::canStep(nav.nav, ChartPeriod::Step::Forward));
    if (!multi_period_title_ || !lv_obj_is_valid(multi_period_title_)) {
        multi_period_title_ = lv_label_create(row);
        lv_obj_clear_flag(multi_period_title_,
                          static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    }
    lv_obj_set_style_text_color(multi_period_title_, active_text_color(), LV_PART_MAIN);
    if (!has_text) {
        lv_obj_add_flag(multi_period_title_, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    const ChartHeaderView::Fonts fonts{UiLocalization::bodyFont18(ui_language), UiLocalization::bodyFont14(ui_language)};
    ChartHeaderTitle::Form form = ChartHeaderTitle::Form::Large;
    if (!ChartHeaderView::place(multi_period_title_, span, fonts, text, form)) {
        LOGE(kTag, "period title does not fit in %d px: %s", static_cast<int>(span.width()), text.one_line);
    }
    lv_obj_clear_flag(multi_period_title_, LV_OBJ_FLAG_HIDDEN);
}

void UiController::step_multi_period(ChartPeriod::Step step) {
    LongRange range = LongRange::Month;
    if (current_screen_id != SCREEN_ID_PAGE_MULTI_CHART || !long_range_of(multi_range_, range)) return;
    PeriodNav &nav = period_navs_[static_cast<size_t>(range)];
    if (!nav.valid || !ChartPeriod::step(nav.nav, step)) return;
    // The sensor charts show the same window when the chart is closed.
    invalidate_active_graph_refresh_cache();
    multi_dirty_ = true;
    sync_multi_period_row();
    update_multi_chart();
}

void UiController::on_info_chart_long_press_event_cb(lv_event_t *e) {
    if (instance_) instance_->on_info_chart_long_press(e);
}
void UiController::on_info_chart_tap_event_cb(lv_event_t *e) {
    if (instance_) instance_->on_info_chart_tap(e);
}
void UiController::on_multi_chart_back_event_cb(lv_event_t *e) {
    if (instance_) instance_->on_multi_chart_back(e);
}
void UiController::on_multi_chart_range_event_cb(lv_event_t *e) {
    if (instance_) instance_->on_multi_chart_range(e);
}
void UiController::on_multi_chart_lines_event_cb(lv_event_t *e) {
    if (instance_) instance_->on_multi_chart_lines(e);
}
void UiController::on_multi_chart_row_event_cb(lv_event_t *e) {
    if (instance_) instance_->on_multi_chart_row(e);
}
void UiController::on_multi_chart_chip_event_cb(lv_event_t *e) {
    if (instance_) instance_->on_multi_chart_chip(e);
}
void UiController::on_multi_chart_period_prev_event_cb(lv_event_t *e) {
    if (instance_ && lv_event_get_code(e) == LV_EVENT_CLICKED) instance_->step_multi_period(ChartPeriod::Step::Back);
}
void UiController::on_multi_chart_period_next_event_cb(lv_event_t *e) {
    if (instance_ && lv_event_get_code(e) == LV_EVENT_CLICKED) {
        instance_->step_multi_period(ChartPeriod::Step::Forward);
    }
}
