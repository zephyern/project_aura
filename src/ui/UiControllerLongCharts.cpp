// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

// The long chart ranges (docs/CHARTS_HISTORY.md): the Month, Year and Lifetime
// buttons of every range group, the ‹ › period header and the charts read from the
// long-term history files.

#include "ui/UiController.h"

#include <stdio.h>
#include <time.h>

#include <utility>

#include "core/InternalRam.h"
#include "core/Logger.h"
#include "modules/ChartsHistory.h"
#include "modules/HourlySummary.h"
#include "modules/LongHistory.h"
#include "ui/ChartHeaderTitle.h"
#include "ui/ChartHeaderView.h"
#include "ui/LongChartLoad.h"
#include "ui/UiLocalization.h"
#include "ui/UiText.h"
#include "ui/ui.h"

namespace {

constexpr const char *kTag = "Charts";
constexpr lv_coord_t kRangeButtonClickArea = 12;

bool windowEnds(ChartPeriod::Rolling kind, const ChartPeriod::Window &window, char *from, size_t from_len, char *to,
                size_t to_len) {
    return ChartPeriod::formatWindowEnds(kind, window, UiText::LabelChartDayTitle(), UiText::LabelChartPeriodTitle(),
                                         &UiText::MonthShortName, from, from_len, to, to_len);
}

bool monthTitle(const ChartPeriod::Window &window, char *from, size_t from_len, char *to, size_t to_len) {
    return windowEnds(ChartPeriod::Rolling::Month, window, from, from_len, to, to_len);
}

bool yearTitle(const ChartPeriod::Window &window, char *from, size_t from_len, char *to, size_t to_len) {
    return windowEnds(ChartPeriod::Rolling::Year, window, from, from_len, to, to_len);
}

} // namespace

struct UiController::LongRangeSpec {
    TempGraphRange graph_range;
    const char *(*button_text)();
    // The reads, grids and periods, shared with the web (LongChartLoad).
    LongChartLoad::Range load;
    // The window's first and last day for the title between ‹ ›
    // (ChartHeaderTitle::periodText); nullptr for a range without periods
    // (no period in the title).
    bool (*title)(const ChartPeriod::Window &window, char *from, size_t from_len, char *to, size_t to_len);
    ChartAxis::Kind ticks;
    // true: the band is one flat step per band slot, over the time its
    // records cover (Month: each local day, LongChartSeries::plotStepBand);
    // false: one band point per slot middle, joined like the line.
    bool step_band;
};

// Indexed by LongRange.
const UiController::LongRangeSpec UiController::kLongRangeSpecs[kLongRangeCount] = {
    {TEMP_GRAPH_RANGE_MONTH, &UiText::LabelChartRangeMonth,
     LongChartLoad::Range::Month, &monthTitle, ChartAxis::Kind::Days, true},
    {TEMP_GRAPH_RANGE_YEAR, &UiText::LabelChartRangeYear,
     LongChartLoad::Range::Year, &yearTitle, ChartAxis::Kind::Months, false},
    {TEMP_GRAPH_RANGE_LIFETIME, &UiText::LabelChartRangeLifetime,
     LongChartLoad::Range::Lifetime, nullptr, ChartAxis::Kind::YearMonths, false},
};

bool UiController::long_range_of(TempGraphRange graph_range, LongRange &range) {
    for (size_t i = 0; i < kLongRangeCount; ++i) {
        if (kLongRangeSpecs[i].graph_range == graph_range) {
            range = static_cast<LongRange>(i);
            return true;
        }
    }
    return false;
}

const UiController::RangeGroup UiController::kRangeGroups[] = {
    {{{&objects_t::btn_temp_range_month, &objects_t::label_btn_temp_range_month},
      {&objects_t::btn_temp_range_year, &objects_t::label_btn_temp_range_year},
      {&objects_t::btn_temp_range_all, &objects_t::label_btn_temp_range_all}},
     &UiController::temp_graph_range_,
     &UiController::set_temperature_info_mode,
     [](InfoSensor s) { return s == INFO_TEMP; },
     [](UiController &ui) {
         ui.info_sensor = INFO_TEMP;
         ui.restore_sensor_info_selection();
     }},
    {{{&objects_t::btn_rh_range_month, &objects_t::label_btn_rh_range_month},
      {&objects_t::btn_rh_range_year, &objects_t::label_btn_rh_range_year},
      {&objects_t::btn_rh_range_all, &objects_t::label_btn_rh_range_all}},
     &UiController::rh_graph_range_,
     &UiController::set_rh_info_mode,
     // Derived humidity readings share the RH panel (UiControllerGraphsDerived.cpp).
     [](InfoSensor s) { return s == INFO_RH || s == INFO_AH || s == INFO_MR || s == INFO_DP; },
     [](UiController &ui) { ui.select_humidity_info(INFO_RH); }},
    {{{&objects_t::btn_voc_range_month, &objects_t::label_btn_voc_range_month},
      {&objects_t::btn_voc_range_year, &objects_t::label_btn_voc_range_year},
      {&objects_t::btn_voc_range_all, &objects_t::label_btn_voc_range_all}},
     &UiController::voc_graph_range_,
     &UiController::set_voc_info_mode,
     [](InfoSensor s) { return s == INFO_VOC; },
     [](UiController &ui) {
         ui.info_sensor = INFO_VOC;
         ui.restore_sensor_info_selection();
     }},
    {{{&objects_t::btn_nox_range_month, &objects_t::label_btn_nox_range_month},
      {&objects_t::btn_nox_range_year, &objects_t::label_btn_nox_range_year},
      {&objects_t::btn_nox_range_all, &objects_t::label_btn_nox_range_all}},
     &UiController::nox_graph_range_,
     &UiController::set_nox_info_mode,
     [](InfoSensor s) { return s == INFO_NOX; },
     [](UiController &ui) {
         ui.info_sensor = INFO_NOX;
         ui.restore_sensor_info_selection();
     }},
    {{{&objects_t::btn_optional_gas_range_month, &objects_t::label_btn_optional_gas_range_month},
      {&objects_t::btn_optional_gas_range_year, &objects_t::label_btn_optional_gas_range_year},
      {&objects_t::btn_optional_gas_range_all, &objects_t::label_btn_optional_gas_range_all}},
     &UiController::optional_gas_graph_range_, &UiController::set_optional_gas_info_mode,
     [](InfoSensor s) { return s == INFO_OPTIONAL_GAS; },
     [](UiController &ui) { ui.select_optional_gas_info(); }},
    {{{&objects_t::btn_hcho_range_month, &objects_t::label_btn_hcho_range_month},
      {&objects_t::btn_hcho_range_year, &objects_t::label_btn_hcho_range_year},
      {&objects_t::btn_hcho_range_all, &objects_t::label_btn_hcho_range_all}},
     &UiController::hcho_graph_range_,
     &UiController::set_hcho_page_mode,
     // AQI shares the HCHO panel (UiControllerGraphsDerived.cpp).
     [](InfoSensor s) { return s == INFO_HCHO || s == INFO_AQI; },
     [](UiController &ui) {
         ui.info_sensor = INFO_HCHO;
         ui.restore_sensor_info_selection();
     }},
    {{{&objects_t::btn_co2_range_month, &objects_t::label_btn_co2_range_month},
      {&objects_t::btn_co2_range_year, &objects_t::label_btn_co2_range_year},
      {&objects_t::btn_co2_range_all, &objects_t::label_btn_co2_range_all}},
     &UiController::co2_graph_range_,
     &UiController::set_co2_info_mode,
     [](InfoSensor s) { return s == INFO_CO2; },
     [](UiController &ui) {
         ui.info_sensor = INFO_CO2;
         ui.restore_sensor_info_selection();
     }},
    {{{&objects_t::btn_pm05_range_month, &objects_t::label_btn_pm05_range_month},
      {&objects_t::btn_pm05_range_year, &objects_t::label_btn_pm05_range_year},
      {&objects_t::btn_pm05_range_all, &objects_t::label_btn_pm05_range_all}},
     &UiController::pm05_graph_range_,
     &UiController::set_pm05_info_mode,
     [](InfoSensor s) { return s == INFO_PM05; },
     [](UiController &ui) { ui.select_pm_info(INFO_PM05); }},
    {{{&objects_t::btn_pm25_4_range_month, &objects_t::label_btn_pm25_4_range_month},
      {&objects_t::btn_pm25_4_range_year, &objects_t::label_btn_pm25_4_range_year},
      {&objects_t::btn_pm25_4_range_all, &objects_t::label_btn_pm25_4_range_all}},
     &UiController::pm25_4_graph_range_, &UiController::set_pm25_4_info_mode,
     [](InfoSensor s) { return s == INFO_PM25 || s == INFO_PM4; },
     [](UiController &ui) { ui.select_pm_info(INFO_PM25); }},
    {{{&objects_t::btn_pm1_10_range_month, &objects_t::label_btn_pm1_10_range_month},
      {&objects_t::btn_pm1_10_range_year, &objects_t::label_btn_pm1_10_range_year},
      {&objects_t::btn_pm1_10_range_all, &objects_t::label_btn_pm1_10_range_all}},
     &UiController::pm1_10_graph_range_, &UiController::set_pm1_10_info_mode,
     [](InfoSensor s) { return s == INFO_PM1 || s == INFO_PM10; },
     [](UiController &ui) { ui.select_pm_info(INFO_PM10); }},
    {{{&objects_t::btn_co_range_month, &objects_t::label_btn_co_range_month},
      {&objects_t::btn_co_range_year, &objects_t::label_btn_co_range_year},
      {&objects_t::btn_co_range_all, &objects_t::label_btn_co_range_all}},
     &UiController::co_graph_range_,
     &UiController::set_co_info_mode,
     [](InfoSensor s) { return s == INFO_CO; },
     [](UiController &ui) { ui.select_pm_info(INFO_CO); }},
    {{{&objects_t::btn_pressure_range_month, &objects_t::label_btn_pressure_range_month},
      {&objects_t::btn_pressure_range_year, &objects_t::label_btn_pressure_range_year},
      {&objects_t::btn_pressure_range_all, &objects_t::label_btn_pressure_range_all}},
     &UiController::pressure_graph_range_, &UiController::set_pressure_info_mode,
     [](InfoSensor s) { return s == INFO_PRESSURE_3H || s == INFO_PRESSURE_24H; },
     [](UiController &ui) { ui.select_pressure_info(INFO_PRESSURE_3H); }},
};
const size_t UiController::kRangeGroupCount = sizeof(kRangeGroups) / sizeof(kRangeGroups[0]);

void UiController::on_long_range_event_cb(lv_event_t *e) {
    if (instance_) instance_->on_long_range_event(e);
}

void UiController::on_chart_period_prev_event_cb(lv_event_t *e) {
    if (instance_ && lv_event_get_code(e) == LV_EVENT_CLICKED) instance_->step_chart_period(ChartPeriod::Step::Back);
}

void UiController::on_chart_period_next_event_cb(lv_event_t *e) {
    if (instance_ && lv_event_get_code(e) == LV_EVENT_CLICKED) {
        instance_->step_chart_period(ChartPeriod::Step::Forward);
    }
}

// Month, Year and Lifetime all follow the one long-term history setting
// (FeatureSettings.h): on, the log writes and the three buttons show.
bool UiController::long_ranges_enabled() const { return storage.config().history_log_enabled; }

const UiController::RangeGroup *UiController::active_range_group() const {
    for (size_t i = 0; i < kRangeGroupCount; ++i) {
        if (kRangeGroups[i].shows(info_sensor)) return &kRangeGroups[i];
    }
    return nullptr;
}

bool UiController::active_long_range(LongRange &range) const {
    const RangeGroup *group = active_range_group();
    return group && info_chart_shown() && long_range_of(this->*group->range, range);
}

void UiController::on_long_range_event(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_VALUE_CHANGED) return;
    // User data: group index * kLongRangeCount + long range (UiEventBinder).
    const size_t index = reinterpret_cast<uintptr_t>(lv_event_get_user_data(e));
    if (index >= kRangeGroupCount * kLongRangeCount) {
        LOGE(kTag, "range button with unknown index %u", static_cast<unsigned>(index));
        return;
    }
    const RangeGroup &group = kRangeGroups[index / kLongRangeCount];
    const LongRange range = static_cast<LongRange>(index % kLongRangeCount);
    if (!group.shows(info_sensor)) group.select(*this);
    this->*group.range = kLongRangeSpecs[static_cast<size_t>(range)].graph_range;
    open_period_navigator(range);
    (this->*group.set_mode)(true);
    update_sensor_info_ui();
}

void UiController::open_period_navigator(LongRange range) {
    const LongRangeSpec &spec = kLongRangeSpecs[static_cast<size_t>(range)];
    PeriodNav &nav = period_navs_[static_cast<size_t>(range)];
    nav.valid = LongChartLoad::navigator(spec.load, longHistory, time(nullptr), nav.nav, nav.first);
    invalidate_active_graph_refresh_cache();
}

void UiController::step_chart_period(ChartPeriod::Step step) {
    LongRange range = LongRange::Month;
    if (!active_long_range(range)) return;
    PeriodNav &nav = period_navs_[static_cast<size_t>(range)];
    if (!nav.valid || !ChartPeriod::step(nav.nav, step)) return;
    invalidate_active_graph_refresh_cache();
    update_sensor_info_ui();
}

bool UiController::period_layout(LongRange range, LongChartSeries::Layout &layout) const {
    const PeriodNav &nav = period_navs_[static_cast<size_t>(range)];
    layout = LongChartSeries::Layout{};
    return nav.valid && LongChartLoad::layout(kLongRangeSpecs[static_cast<size_t>(range)].load, nav.nav.current,
                                              nav.first, time(nullptr), layout);
}

uint16_t UiController::period_line_points(LongRange range) const {
    LongChartSeries::Layout layout;
    if (!period_layout(range, layout)) return 0;
    return static_cast<uint16_t>(LongChartSeries::slotsCovering(layout.start, layout.end, layout.line_slot_seconds));
}

UiController::PeriodChartStatus UiController::load_period_chart(LongRange range, int metric_id, ChartLine chart_line) {
    const LongRangeSpec &spec = kLongRangeSpecs[static_cast<size_t>(range)];
    const PeriodNav &nav = period_navs_[static_cast<size_t>(range)];
    if (!nav.valid) return PeriodChartStatus::ClockNotSet;
    LongChartSeries::Layout layout;
    if (!period_layout(range, layout)) {
        LOGE(kTag, "no time span for %s %ld", LongChartLoad::name(spec.load), static_cast<long>(nav.nav.current));
        return PeriodChartStatus::Unreadable;
    }
    const uint32_t start = layout.start;
    const uint32_t end = layout.end;
    // A derived reading's column has no source (docs/LONG_HISTORY.md).
    DerivedMetrics::Id derived = DerivedMetrics::COUNT;
    const bool is_derived = DerivedMetrics::idForMetric(metric_id, derived);
    const bool has_source =
        !is_derived && ChartsHistory::metricHasSource(static_cast<ChartsHistory::Metric>(metric_id));
    const uint8_t source = is_derived ? 0U : chartsHistory.chartSource(static_cast<ChartsHistory::Metric>(metric_id));
    // The window holding now is read again each hour; any window is read again
    // when the date moves it on (its start changes).
    const time_t now = time(nullptr);
    const uint32_t hour = (now >= static_cast<time_t>(start) && now < static_cast<time_t>(end))
        ? static_cast<uint32_t>(now / HourlySummary::kHourSeconds)
        : 0U;
    // One cache per chart line: the temperature chart's two lines are read
    // separately and kept side by side.
    PeriodChartCache &cache = period_charts_[static_cast<size_t>(chart_line)];
    if (cache.loaded && cache.range == range && cache.metric == metric_id && cache.source == source &&
        cache.period == nav.nav.current && cache.start == start && cache.hour == hour) {
        return PeriodChartStatus::Ready;
    }

    // The same read as the web dashboard's long charts (LongChartLoad).
    LongChartLoad::Chart chart;
    const InternalRam::Snapshot ram_before = InternalRam::read();
    const LongChartLoad::Status load_status = LongChartLoad::load(
        spec.load, longHistory, LongHistory::ChartCaller::MainLoop, layout,
        LongChartLoad::Metric{metric_id, has_source, source}, chart);
    InternalRam::logChange("Charts", LongChartLoad::name(spec.load), ram_before, InternalRam::read());
    switch (load_status) {
        case LongChartLoad::Status::Ready:
            break;
        case LongChartLoad::Status::HistoryOff:
            cache.loaded = false;
            return PeriodChartStatus::HistoryOff;
        case LongChartLoad::Status::NoCard:
            cache.loaded = false;
            return PeriodChartStatus::NoCard;
        case LongChartLoad::Status::Busy:
            return PeriodChartStatus::Busy;
        case LongChartLoad::Status::Unreadable:
            cache.loaded = false;
            return PeriodChartStatus::Unreadable;
    }
    cache.line = std::move(chart.line);
    cache.band = std::move(chart.band);
    cache.band_spans = std::move(chart.band_spans);
    cache.line_grid = chart.line_grid;
    cache.band_grid = chart.band_grid;
    cache.range = range;
    cache.metric = metric_id;
    cache.source = source;
    cache.period = nav.nav.current;
    cache.start = start;
    cache.hour = hour;
    cache.loaded = true;
    return PeriodChartStatus::Ready;
}

UiController::GraphSeriesStats UiController::populate_period_chart_series(lv_obj_t *chart,
                                                                          lv_chart_series_t *series,
                                                                          uint16_t points,
                                                                          LongRange range,
                                                                          int metric_id,
                                                                          const ChartPlot::Options &options,
                                                                          ChartLine line) {
    GraphSeriesStats stats{};
    // The axis and the message belong to the drawing (ChartLine::Main); a
    // second line shares them and may add a message, never remove one.
    const bool main_line = line == ChartLine::Main;
    if (main_line) {
        chart_axis_ = ChartAxis{};
        chart_axis_.kind = kLongRangeSpecs[static_cast<size_t>(range)].ticks;
    }
    const PeriodChartStatus status = load_period_chart(range, metric_id, line);
    switch (status) {
        case PeriodChartStatus::Ready:
            if (main_line) hide_chart_message();
            break;
        case PeriodChartStatus::ClockNotSet:
            show_chart_message(chart, UiText::MsgChartClockNotSet());
            break;
        case PeriodChartStatus::HistoryOff:
            show_chart_message(chart, UiText::MsgChartHistoryOff());
            break;
        case PeriodChartStatus::NoCard:
            show_chart_message(chart, UiText::MsgStorageNoCard());
            break;
        case PeriodChartStatus::Unreadable:
            show_chart_message(chart, UiText::MsgChartHistoryUnreadable());
            break;
        case PeriodChartStatus::Busy:
            // A web operation holds the history for a moment: keep what was
            // loaded for this period, otherwise try again on the next refresh.
            if (main_line) hide_chart_message();
            break;
    }
    const PeriodChartCache &cache = period_charts_[static_cast<size_t>(line)];
    const bool usable = cache.loaded && cache.range == range && cache.metric == metric_id &&
                        cache.source == chartsHistory.chartSource(static_cast<ChartsHistory::Metric>(metric_id)) &&
                        cache.period == period_navs_[static_cast<size_t>(range)].nav.current &&
                        (status == PeriodChartStatus::Ready || status == PeriodChartStatus::Busy);
    if (!usable || cache.line.size() != points || points < 2U) {
        clear_chart_band(line);
        return stats;
    }

    chart_line_values_.resize(points);
    ChartPlot::Stats plot = ChartPlot::plotLine(cache.line.data(), points, options, chart_line_values_.data());
    for (uint16_t i = 0; i < points; ++i) {
        lv_chart_set_value_by_id(chart, series, i, chart_line_values_[i]);
    }
    const int64_t first = LongChartSeries::slotMiddle(cache.line_grid, 0);
    const int64_t last = LongChartSeries::slotMiddle(cache.line_grid, points - 1U);
    if (main_line) {
        chart_axis_.valid = true;
        chart_axis_.first = first;
        chart_axis_.last = last;
    }
    const size_t band_count = cache.band.size();
    std::vector<ChartBand::Point> &band = chart_bands_[static_cast<size_t>(line)].points;
    if (kLongRangeSpecs[static_cast<size_t>(range)].step_band) {
        // Month: the band in day-wide steps, flat over each local day.
        LongChartSeries::plotStepBand(cache.band.data(), cache.band_spans.data(), band_count, options, band, plot);
    } else {
        band.resize(band_count);
        ChartPlot::plotBand(cache.band.data(), band_count, LongChartSeries::slotMiddle(cache.band_grid, 0),
                            cache.band_grid.slot_seconds, options, ChartPlot::BandScale::LineOnly, band.data(), plot);
    }
    show_chart_band(chart, line, series, first, last);

    stats.has_values = plot.has_values;
    stats.min_value = plot.min_value;
    stats.max_value = plot.max_value;
    stats.latest_value = plot.latest_value;
    stats.scale_min = plot.scale_min;
    stats.scale_max = plot.scale_max;
    return stats;
}

void UiController::show_chart_message(lv_obj_t *chart, const char *text) {
    lv_obj_t *container = lv_obj_get_parent(chart);
    if (!chart_message_label_ || !lv_obj_is_valid(chart_message_label_)) {
        chart_message_label_ = lv_label_create(container);
        lv_obj_clear_flag(chart_message_label_,
                          static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
        lv_obj_set_style_text_align(chart_message_label_, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN | LV_STATE_DEFAULT);
    } else if (lv_obj_get_parent(chart_message_label_) != container) {
        lv_obj_set_parent(chart_message_label_, container);
    }
    if (objects.label_sensor_info_title) {
        lv_obj_set_style_text_font(chart_message_label_,
                                   lv_obj_get_style_text_font(objects.label_sensor_info_title, LV_PART_MAIN),
                                   LV_PART_MAIN | LV_STATE_DEFAULT);
    }
    lv_obj_set_style_text_color(chart_message_label_, active_text_color(), LV_PART_MAIN | LV_STATE_DEFAULT);
    safe_label_set_text(chart_message_label_, text);
    lv_obj_align_to(chart_message_label_, chart, LV_ALIGN_CENTER, 0, 0);
    lv_obj_clear_flag(chart_message_label_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(chart_message_label_);
}

void UiController::hide_chart_message() {
    if (chart_message_label_ && lv_obj_is_valid(chart_message_label_)) {
        lv_obj_add_flag(chart_message_label_, LV_OBJ_FLAG_HIDDEN);
    }
}

void UiController::sync_long_range_buttons() {
    const bool enabled = long_ranges_enabled();
    for (size_t r = 0; r < kLongRangeCount; ++r) {
        const TempGraphRange graph_range = kLongRangeSpecs[r].graph_range;
        for (size_t i = 0; i < kRangeGroupCount; ++i) {
            const RangeGroup &group = kRangeGroups[i];
            if (!enabled && this->*group.range == graph_range) {
                // Turned off while on show: back to the default range.
                this->*group.range = TEMP_GRAPH_RANGE_3H;
                invalidate_active_graph_refresh_cache();
            }
            lv_obj_t *button = objects.*group.long_buttons[r].button;
            if (!button) continue;
            lv_obj_add_flag(button, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_CHECKABLE));
            lv_obj_set_ext_click_area(button, kRangeButtonClickArea);
            set_visible(button, enabled);
            if (this->*group.range == graph_range) {
                lv_obj_add_state(button, LV_STATE_CHECKED);
            } else {
                lv_obj_clear_state(button, LV_STATE_CHECKED);
            }
        }
    }
}

void UiController::sync_chart_period_header() {
    // A main-screen card picks its sensor before the sensor screen is built
    // (UiControllerEvents on_card_*_event, then pending_screen_id); the screen's
    // own build runs restore_sensor_info_selection again, so wait for that.
    if (!objects.page_sensors_info) return;
    const bool pressure_overlay = (info_sensor == INFO_PRESSURE_3H || info_sensor == INFO_PRESSURE_24H) &&
                                  pressure_altitude_overlay_open_;
    LongRange range = LongRange::Month;
    const bool long_active = active_long_range(range);
    const bool period = long_active && kLongRangeSpecs[static_cast<size_t>(range)].title && !pressure_overlay;
    // Full screen: the title names the sensor, the range and the period
    // (docs/CHARTS_HISTORY.md, "Top bar title"); the period arrows are hidden.
    const bool full = chart_full_.full() && !pressure_overlay;
    if (!long_active || pressure_overlay) hide_chart_message();
    if (!period && !full) {
        // The sensor's name is back in the top bar (the altitude panel hides
        // it on its own, sync_pressure_altitude_ui).
        if (!pressure_overlay) set_visible(objects.label_sensor_info_title, true);
        set_visible(objects.btn_chart_period_prev, false);
        set_visible(objects.btn_chart_period_next, false);
        if (chart_period_title_ && lv_obj_is_valid(chart_period_title_)) {
            lv_obj_add_flag(chart_period_title_, LV_OBJ_FLAG_HIDDEN);
        }
        return;
    }
    lv_obj_t *title = objects.label_sensor_info_title;
    lv_obj_t *prev = objects.btn_chart_period_prev;
    lv_obj_t *next = objects.btn_chart_period_next;
    if (!title || !prev || !next) {
        LOGE(kTag, "chart period header objects missing");
        return;
    }
    // This title replaces the sensor name in the top bar.
    lv_obj_t *header = lv_obj_get_parent(title);
    if (!chart_period_title_ || !lv_obj_is_valid(chart_period_title_)) {
        chart_period_title_ = lv_label_create(header);
        lv_obj_clear_flag(chart_period_title_,
                          static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    }
    lv_obj_set_style_text_color(chart_period_title_, lv_obj_get_style_text_color(title, LV_PART_MAIN),
                                LV_PART_MAIN | LV_STATE_DEFAULT);

    // The period: a Month or Year window, or the range's name before the
    // clock is set.
    ChartHeaderTitle::Text period_text;
    bool has_period = false;
    bool clock_set = false;
    if (period) {
        clock_set = period_navs_[static_cast<size_t>(range)].valid;
        has_period = (clock_set || !full) && period_title(range, period_text);
    }

    ChartHeaderTitle::Text text;
    ChartHeaderView::Span span;
    bool ready = false;
    if (full) {
        const RangeGroup *group = active_range_group();
        const char *range_name = group ? graph_range_text(this->*group->range) : nullptr;
        ready = ChartHeaderTitle::fullText(lv_label_get_text(title), range_name,
                                           has_period ? period_text.one_line : nullptr, text);
        if (!ready) LOGE(kTag, "no full-screen title for sensor %d", static_cast<int>(info_sensor));
        set_visible(prev, false);
        set_visible(next, false);
        if (ready && !ChartHeaderView::room(header, {objects.dot_sensor_info, objects.label_sensor_value,
                                                     objects.label_sensor_info_unit},
                                            {chart_full_arrow_}, span)) {
            LOGE(kTag, "no room in the top bar for the full-screen title");
            ready = false;
        }
    } else {
        text = period_text;
        ready = has_period;
        ChartHeaderView::Span bar;
        if (!ChartHeaderView::room(header, {objects.dot_sensor_info, objects.label_sensor_value,
                                            objects.label_sensor_info_unit, objects.btn_set_altitude},
                                   {objects.btn_info_graph, objects.btn_back_1}, bar)) {
            LOGE(kTag, "no room in the top bar for the period title");
            ready = false;
        } else {
            span = ChartHeaderView::placeArrows(prev, next, bar);
        }
        const PeriodNav &nav = period_navs_[static_cast<size_t>(range)];
        set_visible(prev, clock_set && ChartPeriod::canStep(nav.nav, ChartPeriod::Step::Back));
        set_visible(next, clock_set && ChartPeriod::canStep(nav.nav, ChartPeriod::Step::Forward));
        lv_obj_move_foreground(prev);
        lv_obj_move_foreground(next);
    }
    set_visible(title, false);
    if (!ready) {
        lv_obj_add_flag(chart_period_title_, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    const ChartHeaderView::Fonts fonts{UiLocalization::bodyFont18(ui_language), UiLocalization::bodyFont14(ui_language)};
    ChartHeaderTitle::Form form = ChartHeaderTitle::Form::Large;
    if (!ChartHeaderView::place(chart_period_title_, span, fonts, text, form)) {
        LOGE(kTag, "top bar title does not fit in %d px: %s", static_cast<int>(span.width()), text.one_line);
    }
    lv_obj_clear_flag(chart_period_title_, LV_OBJ_FLAG_HIDDEN);
}

bool UiController::long_range_has_periods(LongRange range) {
    return kLongRangeSpecs[static_cast<size_t>(range)].title != nullptr;
}

UiController::ChartAxis::Kind UiController::long_range_ticks(LongRange range) {
    return kLongRangeSpecs[static_cast<size_t>(range)].ticks;
}

LongChartLoad::Range UiController::long_range_load(LongRange range) {
    return kLongRangeSpecs[static_cast<size_t>(range)].load;
}

bool UiController::period_title(LongRange range, ChartHeaderTitle::Text &out) const {
    const LongRangeSpec &spec = kLongRangeSpecs[static_cast<size_t>(range)];
    if (!spec.title) return false;
    const PeriodNav &nav = period_navs_[static_cast<size_t>(range)];
    if (!nav.valid) return ChartHeaderTitle::plainText(spec.button_text(), out);
    char from[ChartPeriod::kWindowEndCapacity];
    char to[ChartPeriod::kWindowEndCapacity];
    ChartPeriod::Window window;
    if (!LongChartLoad::window(spec.load, nav.nav.current, time(nullptr), window)) {
        LOGE(kTag, "no %s window %ld for the title", LongChartLoad::name(spec.load),
             static_cast<long>(nav.nav.current));
        return false;
    }
    if (spec.title(window, from, sizeof(from), to, sizeof(to)) && ChartHeaderTitle::periodText(from, to, out)) {
        return true;
    }
    LOGE(kTag, "%s title does not fit or its template is invalid for this language", LongChartLoad::name(spec.load));
    return false;
}

const char *UiController::graph_range_text(TempGraphRange graph_range) {
    // The short ranges' buttons say "1h", "3h" and "24h" in every language
    // (ui/screens.c).
    switch (graph_range) {
        case TEMP_GRAPH_RANGE_1H: return "1h";
        case TEMP_GRAPH_RANGE_3H: return "3h";
        case TEMP_GRAPH_RANGE_24H: return "24h";
        default: break;
    }
    LongRange range = LongRange::Month;
    if (long_range_of(graph_range, range)) return kLongRangeSpecs[static_cast<size_t>(range)].button_text();
    return nullptr;
}

void UiController::update_long_range_texts() {
    for (size_t r = 0; r < kLongRangeCount; ++r) {
        for (size_t i = 0; i < kRangeGroupCount; ++i) {
            lv_obj_t *label = objects.*kRangeGroups[i].long_buttons[r].label;
            if (label) safe_label_set_text_static(label, kLongRangeSpecs[r].button_text());
        }
    }
}

bool UiController::fill_calendar_ticks(uint8_t label_count,
                                       int64_t (&at)[ChartPeriod::kMaxSpanTicks],
                                       char (&text)[ChartPeriod::kMaxSpanTicks][kCalendarTickTextLen],
                                       uint8_t &count) const {
    count = 0;
    const uint8_t room = label_count < ChartPeriod::kMaxSpanTicks ? label_count : ChartPeriod::kMaxSpanTicks;
    ChartPeriod::SpanTick ticks[ChartPeriod::kMaxSpanTicks];
    bool found = false;
    switch (chart_axis_.kind) {
        case ChartAxis::Kind::Days:
            found = ChartPeriod::monthWindowTicks(chart_axis_.first, chart_axis_.last, room, ticks, count);
            break;
        case ChartAxis::Kind::Months:
            found = ChartPeriod::yearWindowTicks(chart_axis_.first, chart_axis_.last, room, ticks, count);
            break;
        case ChartAxis::Kind::YearMonths:
            found = ChartPeriod::spanTicks(chart_axis_.first, chart_axis_.last, room, ticks, count);
            break;
        case ChartAxis::Kind::Recent:
            break;
    }
    if (!found) {
        LOGE(kTag, "no calendar labels for the chart from %lld to %lld", static_cast<long long>(chart_axis_.first),
             static_cast<long long>(chart_axis_.last));
        count = 0;
        return false;
    }
    for (uint8_t i = 0; i < count; ++i) {
        bool fits = false;
        if (chart_axis_.kind == ChartAxis::Kind::Days) {
            // The day of the month; the title names the months.
            const int written = snprintf(text[i], sizeof(text[i]), "%d", static_cast<int>(ticks[i].day));
            fits = written > 0 && static_cast<size_t>(written) < sizeof(text[i]);
        } else if (chart_axis_.kind == ChartAxis::Kind::Months) {
            const int written = snprintf(text[i], sizeof(text[i]), "%s", UiText::MonthShortName(ticks[i].month));
            fits = written > 0 && static_cast<size_t>(written) < sizeof(text[i]);
        } else {
            fits = ChartPeriod::formatSpanTick(ticks[i], text[i], sizeof(text[i]));
        }
        if (!fits) {
            LOGE(kTag, "chart label %u does not fit", static_cast<unsigned>(i));
            count = 0;
            return false;
        }
        at[i] = ticks[i].at;
    }
    return true;
}
