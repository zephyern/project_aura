// SPDX-FileCopyrightText: 2025-2026 Volodymyr Papush (21CNCStudio)
// SPDX-License-Identifier: GPL-3.0-or-later
// GPL-3.0-or-later: https://www.gnu.org/licenses/gpl-3.0.html
// Want to use this code in a commercial product while keeping modifications proprietary?
// Purchase a Commercial License: see COMMERCIAL_LICENSE_SUMMARY.md

#pragma once

#include <Arduino.h>
#include "config/AppData.h"
#include "config/AppConfig.h"
#include "core/ConnectivityRuntime.h"
#include "core/MqttRuntimeState.h"
#include "core/NetworkCommandQueue.h"
#include "modules/DisplayThresholds.h"
#include "ui/UiCo2Workflow.h"
#include "ui/UiTimeZoneDraft.h"
#include "ui/UiDeferredUnload.h"
#include "ui/StorageStatusMessage.h"
#include "ui/ChartBand.h"
#include "ui/ChartPlot.h"
#include "ui/DerivedChart.h"
#include "ui/ChartPeriod.h"
#include "ui/LongChartSeries.h"
#include "ui/LongChartLoad.h"
#include "ui/ChartHoldHint.h"
#include "ui/ChartHeaderTitle.h"
#include "ui/ChartFullScreen.h"
#include "ui/ChartFullScreenView.h"
#include "ui/RangeRowView.h"
#include "ui/ChartAxisView.h"
#include "ui/ChartFrameTable.h"
#include "ui/ChartStockAxis.h"
#include "ui/ChartValueAxis.h"
#include "ui/MultiChartAxis.h"
#include "ui/MultiChartPalette.h"
#include "ui/MultiChartSelection.h"
#include <vector>
#include "web/WebUiBridge.h"
#include <lvgl.h>
#include "modules/SensorManager.h"
#include "modules/TimeManager.h"
#include "modules/FeatureSettings.h"
#include "modules/WeatherManager.h"
#include "ui/UiOutdoorTemp.h"

class StorageManager;
class AuraNetworkManager;
class MqttManager;
class ChartsHistory;
class DailyExtremaHistory;
class LongHistory;
struct _objects_t; // ui/screens.h (EEZ generated)
typedef struct _objects_t objects_t;
class ThemeManager;
class BacklightManager;
class NightModeManager;
class FanControl;
class UiEventBinder;
class UiBootFlow;
class UiLocalization;
class UiScreenFlow;
class UiRenderLoop;

struct UiContext {
    StorageManager &storage;
    AuraNetworkManager &networkManager;
    MqttManager &mqttManager;
    ConnectivityRuntime &connectivityRuntime;
    MqttRuntimeState &mqttRuntimeState;
    WebUiBridge &webUiBridge;
    DisplayThresholdManager &displayThresholds;
    NetworkCommandQueue &networkCommandQueue;
    SensorManager &sensorManager;
    ChartsHistory &chartsHistory;
    DailyExtremaHistory &dailyExtremaHistory;
    LongHistory &longHistory;
    WeatherManager &weatherManager;
    TimeManager &timeManager;
    ThemeManager &themeManager;
    BacklightManager &backlightManager;
    NightModeManager &nightModeManager;
    FanControl &fanControl;
    SensorData &currentData;
    bool &night_mode;
    bool &temp_units_c;
    bool &led_indicators_enabled;
    bool &alert_blink_enabled;
    bool &co2_asc_enabled;
    float &temp_offset;
    float &hum_offset;
};

class UiController {
public:
    explicit UiController(const UiContext &context);

    void setLvglReady(bool ready);
    bool begin();
    bool isLvglReady() const { return lvgl_ready; }
    bool isLvglRuntimeHealthy() const;
    void onSensorPoll(const SensorManager::PollResult &poll);
    void onTimePoll(const TimeManager::PollResult &poll);
    void markDatetimeDirty();
    void markWebPagePanelDirty();
    void apply_auto_night_now();
    void mqtt_sync_with_wifi();
    void poll(uint32_t now_ms);

    bool webNightModeEnabled() const { return night_mode; }
    bool webNightModeLocked() const;
    bool webBacklightOn() const;
    bool webUnitsC() const { return temp_units_c; }
    float webTempOffset() const { return temp_offset; }
    float webHumOffset() const { return hum_offset; }

    bool webSetNightMode(bool enabled);
    bool webSetBacklight(bool enabled);
    bool webSetNtpEnabled(bool enabled);
    bool webSetNtpServer(const String &server);
    bool webSetUnitsC(bool units_c);
    bool webSetOffsets(float temp_offset_c, float hum_offset_pct);
    void webSetFirmwareUpdateScreen(const WebUiBridge::FirmwareUpdateScreenRequest &request);
    void webRequestRestart();

private:
    friend class UiEventBinder;
    friend class UiBootFlow;
    friend class UiLocalization;
    friend class UiScreenFlow;
    friend class UiRenderLoop;

    enum ConfirmAction {
        CONFIRM_NONE = 0,
        CONFIRM_VOC_RESET,
        CONFIRM_RESTART,
        CONFIRM_FACTORY_RESET,
    };
    using Co2CalibOverlayMode = UiCo2Workflow::OverlayMode;
    enum InfoSensor {
        INFO_NONE = 0,
        INFO_TEMP,
        INFO_VOC,
        INFO_NOX,
        INFO_OPTIONAL_GAS,
        INFO_HCHO,
        INFO_AQI,
        INFO_CO2,
        INFO_RH,
        INFO_AH,
        INFO_MR,
        INFO_DP,
        INFO_PM05,
        INFO_PM25,
        INFO_PM4,
        INFO_PM10,
        INFO_PM1,
        INFO_CO,
        INFO_PRESSURE_3H,
        INFO_PRESSURE_24H,
    };
    enum TempGraphRange {
        TEMP_GRAPH_RANGE_1H = 0,
        TEMP_GRAPH_RANGE_3H,
        TEMP_GRAPH_RANGE_24H,
        TEMP_GRAPH_RANGE_MONTH, // history.log_enabled (long-term history); docs/CHARTS_HISTORY.md
        TEMP_GRAPH_RANGE_YEAR,  // history.log_enabled
        TEMP_GRAPH_RANGE_LIFETIME, // history.log_enabled
    };
    enum GraphZoneTone : uint8_t {
        GRAPH_ZONE_NONE = 0,
        GRAPH_ZONE_RED,
        GRAPH_ZONE_ORANGE,
        GRAPH_ZONE_YELLOW,
        GRAPH_ZONE_GREEN,
        GRAPH_ZONE_BLUE,
    };
    static constexpr uint8_t kMaxGraphZoneBands = 7;
    static constexpr uint8_t kMaxGraphZoneBounds = kMaxGraphZoneBands + 1;
    struct SensorGraphProfile {
        float min_span = 1.0f;
        float fallback_value = 0.0f;
        uint8_t vertical_divisions = 15;
        uint8_t horizontal_divisions_min = 3;
        uint8_t horizontal_divisions_max = 12;
        const char *unit = nullptr;
        const char *label_min = "MIN";
        const char *label_now = "NOW";
        const char *label_max = "MAX";
        uint8_t zone_count = 0;
        float zone_bounds[kMaxGraphZoneBounds] = {};
        GraphZoneTone zone_tones[kMaxGraphZoneBands] = {};
    };
    struct GraphSeriesStats {
        bool has_values = false;
        float min_value = 0.0f;
        float max_value = 0.0f;
        float latest_value = 0.0f;
        // What the Y axis must cover: the line, widened by the band when it is drawn.
        float scale_min = 0.0f;
        float scale_max = 0.0f;
    };
    // Storage value -> display value for a chart (docs/CHARTS_HISTORY.md).
    enum class GraphValueTransform : uint8_t { None, Temperature, Pressure };
    struct GraphAxisRange {
        float y_min_display = 0.0f;
        float y_max_display = 0.0f;
        float step = 1.0f;
        lv_coord_t y_min = 0;
        lv_coord_t y_max = 1;
        uint8_t horizontal_divisions = 3;
    };
    void update_temp_offset_label();
    void update_hum_offset_label();
    void update_wifi_ui();
    void update_mqtt_ui();
    void update_status_icons();
    void update_ui();
    void pollBacklightWithLvglLockHeld();
    void renderUiWithLvglLockHeld(uint32_t now);
    bool publishFinalBacklightRuntimeAndRelease();
    bool quiesceLvglAndAbortBacklightWake();
    void refreshConnectivitySnapshot();
    void syncConnectivityRuntime();
    void publishWebUiSnapshot();
    void processWebUiBridgeCommands();
    WebUiBridge::Snapshot buildWebUiSnapshot() const;
    bool consumeNetworkUiDirty();
    bool consumeMqttUiDirty();
    void applyPendingWifiEnabled();
    void setMqttScreenOpenState(bool open);
    void setThemeScreenOpenState(bool open);
    void setWifiEnabledFromUi(bool enabled);
    void setMqttUserEnabledFromUi(bool enabled);
    void requestMqttReconnectFromUi();
    void requestWifiReconnectFromUi();
    void toggleWifiApModeFromUi();
    void clearWifiCredentialsFromUi();
    void markWifiUiDirty();
    void update_sensor_info_ui();
    void restore_sensor_info_selection();
    void refresh_texts_for_screen(int screen_id);
    void select_humidity_info(InfoSensor sensor);
    void select_pm_info(InfoSensor sensor);
    void select_pressure_info(InfoSensor sensor);
    void select_optional_gas_info();
    void sync_info_graph_button_state();
    bool should_show_threshold_dots() const;
    // The open sensor page has a chart (pressure only once the altitude is set).
    bool info_sensor_has_chart() const;
    // The open sensor page shows its chart: the saved pick, if it has one
    // (ui/InfoChartView.h).
    bool info_chart_shown() const;
    // Shows the open sensor page's chart or text, as info_chart_shown().
    void apply_info_chart_view();
    void sync_threshold_dots_visibility();
    void set_temperature_info_mode(bool graph_mode);
    // Weather on (docs/WEATHER.md): the temperature card splits into indoor
    // (top) and outdoor (bottom), and the temperature chart adds the outdoor line.
    void update_temp_card_weather();
    void sync_temp_card_visibility();
    lv_chart_series_t *ensure_outdoor_temp_series(lv_obj_t *chart);
    void remove_outdoor_temp_series(lv_obj_t *chart);
    void update_temp_chart_legend(bool shown);
    lv_color_t outdoor_dot_color(UiOutdoorTemp::DotLook look);
    // The outdoor temperature line, on the temperature chart and the multi-sensor chart.
    static constexpr uint32_t kOutdoorTempLineColour = MultiChartPalette::kOutdoorTemperature;
    void set_rh_info_mode(bool graph_mode);
    void set_voc_info_mode(bool graph_mode);
    void set_nox_info_mode(bool graph_mode);
    void set_optional_gas_info_mode(bool graph_mode);
    void set_hcho_info_mode(bool graph_mode);
    // The derived readings' charts (dew point, absolute humidity, mold risk,
    // AQI) behind charts.derived_enabled (UiControllerGraphsDerived.cpp).
    bool derived_charts_enabled() const;
    static bool derived_id_of(InfoSensor sensor, DerivedMetrics::Id &id);
    // `sensor` is a derived reading and its chart is on.
    bool derived_chart_sensor(InfoSensor sensor) const;
    // `sensor`'s chart is the RH chart panel: RH, or a derived humidity
    // reading with its chart on.
    bool humidity_chart_sensor(InfoSensor sensor) const;
    // Moves the RH chart panel into the humidity page shown and hides that
    // page's band text while the chart shows.
    void sync_humidity_chart_host(bool graph_mode);
    // The humidity chart's range row (ui/RangeRow.h): with the chart on, the
    // range buttons shown, the page's pair (AH | RH, or MR | DP, which the
    // MR/DP page otherwise stacks down the right side) and the full-screen
    // arrow's room share one row without overlapping; without it every
    // button is back at its generated place.
    void sync_humidity_range_row(bool chart_row);
    void set_aqi_info_mode(bool graph_mode);
    // The HCHO panel's mode for the page shown: AQI with its chart on, else HCHO.
    void set_hcho_page_mode(bool graph_mode);
    void update_derived_info_graph();
    static GraphZoneTone derived_zone_tone(DerivedChart::Tone tone);
    void set_co2_info_mode(bool graph_mode);
    void set_co_info_mode(bool graph_mode);
    void set_pm05_info_mode(bool graph_mode);
    void set_pm25_4_info_mode(bool graph_mode);
    void set_pm1_10_info_mode(bool graph_mode);
    void set_pressure_info_mode(bool graph_mode);
    uint16_t graph_points_for_range(TempGraphRange range) const;
    uint8_t graph_vertical_divisions_for_range(TempGraphRange range) const;
    void apply_standard_info_chart_theme(lv_obj_t *chart, uint8_t horizontal_divisions, uint8_t vertical_divisions);
    lv_chart_series_t *ensure_info_chart_series(lv_obj_t *chart, uint16_t points);
    // A sensor chart has one line; the temperature chart adds the outdoor
    // line while weather is on (docs/WEATHER.md). Drawing ChartLine::Main
    // starts a new drawing (every band is cleared); ChartLine::Second is drawn
    // after it on the same chart and axis.
    enum class ChartLine : uint8_t { Main = 0, Second = 1 };
    static constexpr size_t kChartLineCount = 2;
    GraphSeriesStats populate_info_chart_series(lv_obj_t *chart,
                                                lv_chart_series_t *series,
                                                uint16_t points,
                                                TempGraphRange range,
                                                int metric_id,
                                                float point_scale,
                                                bool require_non_negative,
                                                GraphValueTransform transform = GraphValueTransform::None,
                                                ChartLine line = ChartLine::Main);
    ChartPlot::Options graph_plot_options(float point_scale,
                                          bool require_non_negative,
                                          GraphValueTransform transform) const;
    static float graph_temperature_transform(float value, const void *context);
    static float graph_pressure_transform(float value, const void *context);
    // The faded min/max band (charts.band_enabled): one overlay object, moved to
    // the visible chart and drawn just below it, with one band per line, each
    // in its line's colour.
    bool chart_band_enabled() const;
    void show_chart_band(lv_obj_t *chart, ChartLine line, lv_chart_series_t *series, int64_t pos_first,
                         int64_t pos_last);
    void clear_chart_band(ChartLine line);
    void hide_chart_band();
    static void on_chart_band_draw_cb(lv_event_t *e);
    static void on_chart_frame_deleted_cb(lv_event_t *e);
    void draw_chart_band(lv_layer_t *layer);
    // The long ranges (docs/CHARTS_HISTORY.md), read from the long-term
    // history: one calendar month or one calendar year, stepped with ‹ ›, or
    // the whole history (Lifetime).
    enum class LongRange : uint8_t { Month, Year, Lifetime };
    static constexpr size_t kLongRangeCount = 3;
    // One row per range-button group, so the long-range buttons are bound,
    // styled, shown and handled by one table, not per sensor.
    struct RangeButton {
        lv_obj_t *objects_t::*button;
        lv_obj_t *objects_t::*label;
    };
    struct RangeGroup {
        RangeButton long_buttons[kLongRangeCount]; // indexed by LongRange
        TempGraphRange UiController::*range;
        void (UiController::*set_mode)(bool);
        bool (*shows)(InfoSensor sensor);
        void (*select)(UiController &ui);
    };
    static const RangeGroup kRangeGroups[];
    // The multi-sensor chart's range buttons, and the sensor charts that open it.
    struct MultiRange {
        lv_obj_t *objects_t::*button;
        TempGraphRange range;
    };
    static const MultiRange kMultiRanges[];
    static const size_t kMultiRangeCount;
    static lv_obj_t *objects_t::*const kInfoCharts[];
    struct MultiSeriesStyle;
    static const MultiSeriesStyle kMultiSeriesStyles[];
    static const size_t kInfoChartCount;
    static const size_t kRangeGroupCount;
    // What each long range reads and shows (UiControllerLongCharts.cpp).
    struct LongRangeSpec;
    static const LongRangeSpec kLongRangeSpecs[kLongRangeCount];
    static bool long_range_of(TempGraphRange graph_range, LongRange &range);
    // A range's name as its button shows it ("24h", "Month"); null for an unknown range.
    static const char *graph_range_text(TempGraphRange graph_range);
    // What one long range shows, for the multi-sensor chart, which has its
    // own drawing (kLongRangeSpecs lives in UiControllerLongCharts.cpp).
    static bool long_range_has_periods(LongRange range);
    static LongChartLoad::Range long_range_load(LongRange range);
    enum class PeriodChartStatus : uint8_t { Ready, ClockNotSet, HistoryOff, NoCard, Unreadable, Busy };
    // What the time labels under the chart show: clock times back from the
    // newest five-minute entry, or the day of the month (every fifth day) /
    // every second month / the calendar periods across [first, last].
    struct ChartAxis {
        enum class Kind : uint8_t { Recent, Days, Months, YearMonths };
        Kind kind = Kind::Recent;
        bool valid = false;
        int64_t first = 0;
        int64_t last = 0;
    };
    // The period on show for one long range and how far ‹ › may go.
    struct PeriodNav {
        ChartPeriod::Navigator nav{};
        bool valid = false; // false until the clock gave a local date
        uint32_t first = 0; // Lifetime: UTC start of the oldest record
    };
    static ChartAxis::Kind long_range_ticks(LongRange range);
    // The title between ‹ ›: the window on show ("Nov 30 – Dec 29"), or the
    // range's name before the clock is set. False (logged) when it cannot be
    // made, or for a range without periods (All).
    bool period_title(LongRange range, ChartHeaderTitle::Text &out) const;
    bool long_ranges_enabled() const;
    const RangeGroup *active_range_group() const;
    bool active_long_range(LongRange &range) const;
    void on_long_range_event(lv_event_t *e);
    void open_period_navigator(LongRange range);
    void step_chart_period(ChartPeriod::Step step);
    // The multi-sensor chart (UiControllerMultiChart.cpp, docs/CHARTS_HISTORY.md).
    bool multi_chart_enabled() const;
    static bool info_sensor_metric(InfoSensor sensor, ChartsHistory::Metric &metric);
    const char *multi_series_name(int metric) const;
    const char *multi_series_unit(int metric) const;
    bool ensure_multi_selection();
    void open_multi_chart(ChartsHistory::Metric metric);
    void on_info_chart_long_press(lv_event_t *e);
    // A tap on a sensor chart shows "Hold chart to compare" (ui/ChartHoldHint.h).
    void on_info_chart_tap(lv_event_t *e);
    void apply_chart_hold_hint(ChartHoldHint::Action action, lv_obj_t *chart);
    void tick_chart_hold_hint(uint32_t now_ms);
    // Full-screen sensor chart (UiControllerChartFullScreen.cpp).
    bool chart_fullscreen_enabled() const;
    // The open sensor page's chart panel and chart; false on a page with none.
    bool active_chart_panel(lv_obj_t *&panel, lv_obj_t *&chart) const;
    // The page shows its chart and no overlay covers it.
    bool chart_fullscreen_chart_shown() const;
    // Shows or hides the arrow and ends full screen when it no longer applies.
    void sync_chart_fullscreen();
    void on_chart_fullscreen_event(lv_event_t *e);
    static void on_chart_fullscreen_event_cb(lv_event_t *e);
    // Ends full screen and deletes the arrow and host (page left or sensor changed).
    void release_chart_fullscreen();
    void on_multi_chart_back(lv_event_t *e);
    void on_multi_chart_range(lv_event_t *e);
    void on_multi_chart_lines(lv_event_t *e);
    void on_multi_chart_row(lv_event_t *e);
    void on_multi_chart_chip(lv_event_t *e);
    void enter_multi_chart();
    void release_multi_chart_runtime_objects();
    void rebuild_multi_chart_lists();
    void sync_multi_chart_controls();
    void update_multi_chart();
    void draw_multi_chart();
    struct MultiAxisFit {
        bool valid = false;
        MultiChartAxis::Axis axis{};
    };
    MultiAxisFit fit_multi_axis(MultiChartSelection::Axis axis, uint16_t points);
    void plot_multi_axis(MultiChartSelection::Axis axis, const MultiAxisFit &fit, uint16_t points);
    void place_multi_axis_labels(MultiChartSelection::Axis axis, const MultiAxisFit &fit);
    // Month, Year and All (docs/CHARTS_HISTORY.md, "Multi-sensor chart"):
    // every selected line from one read of the long-term history, into
    // multi_long_ (PSRAM); the samples one line draws, null when it has none.
    PeriodChartStatus load_multi_long(LongRange range);
    const ChartPlot::Sample *multi_series_samples(size_t index, uint16_t points);
    void release_multi_long();
    void show_multi_long_message(const char *text);
    void sync_multi_period_row();
    void step_multi_period(ChartPeriod::Step step);
    lv_obj_t *add_multi_series_chip(lv_obj_t *parent, size_t index, lv_event_cb_t cb);
    void update_multi_chart_texts();
    // The MORE settings page (second Settings page): on-device switches for
    // the optional features, saved through FeatureSettings like the web page.
    struct MoreSwitch {
        lv_obj_t *objects_t::*button;
        FeatureSettings::Switch which;
    };
    static const MoreSwitch kMoreSwitches[];
    static const size_t kMoreSwitchCount;
    FeatureSettings::Targets feature_targets();
    void on_settings_more(lv_event_t *e);
    void on_settings_more_back(lv_event_t *e);
    void on_more_switch(lv_event_t *e);
    void on_more_card_full(lv_event_t *e);
    // Logs a refused or failed switch and sets more_note_.
    void note_more_result(FeatureSettings::Result result, unsigned which);
    void sync_settings_more();
    void update_settings_more_texts();
    // Set when a switch was refused because no SD card is ready; the page
    // says a card is required until a switch saves or the page is opened again.
    // Why the last MORE switch was refused, shown in the note label.
    enum class MoreNote : uint8_t { None, CardRequired, LogBusy, LogFailed };
    MoreNote more_note_ = MoreNote::None;
    static void on_settings_more_event_cb(lv_event_t *e);
    static void on_settings_more_back_event_cb(lv_event_t *e);
    static void on_more_switch_event_cb(lv_event_t *e);
    static void on_more_card_full_event_cb(lv_event_t *e);
    // ChartsHistory metric ids, or a derived reading's id (DerivedMetrics::metricId),
    // worked out from each entry at draw time.
    void read_recent_samples(int metric_id, uint16_t points, std::vector<ChartPlot::Sample> &out) const;
    uint16_t period_line_points(LongRange range) const;
    bool period_layout(LongRange range, LongChartSeries::Layout &layout) const;
    PeriodChartStatus load_period_chart(LongRange range, int metric_id, ChartLine line);
    GraphSeriesStats populate_period_chart_series(lv_obj_t *chart,
                                                  lv_chart_series_t *series,
                                                  uint16_t points,
                                                  LongRange range,
                                                  int metric_id,
                                                  const ChartPlot::Options &options,
                                                  ChartLine line);
    void show_chart_message(lv_obj_t *chart, const char *text);
    void hide_chart_message();
    void sync_long_range_buttons();
    void sync_chart_period_header();
    void update_long_range_texts();
    // The Month, Year and Lifetime charts' time labels: each calendar
    // period's middle and name (ChartPeriod), at most label_count of them.
    static constexpr size_t kCalendarTickTextLen = 24;
    bool fill_calendar_ticks(uint8_t label_count,
                             int64_t (&at)[ChartPeriod::kMaxSpanTicks],
                             char (&text)[ChartPeriod::kMaxSpanTicks][kCalendarTickTextLen],
                             uint8_t &count) const;
    // Value axis and pinned tags of the single-sensor charts
    // (docs/CHARTS_HISTORY.md, "Value axis"; UiControllerValueAxis.cpp).
    // charts.axis_enabled off: the stock range and corner tags, unchanged.
    bool chart_axis_enabled() const;
    // The chart's value range: the value scale (apply_value_axis) with the
    // switch on, the stock range (apply_stock_axis) with it off.
    bool apply_chart_axis(lv_obj_t *chart,
                          float low,
                          float high,
                          const ChartValueAxis::Limits &limits,
                          const char *unit,
                          uint8_t vertical_divisions,
                          const ChartStockAxis::Range &stock,
                          GraphAxisRange &out);
    void apply_stock_axis(lv_obj_t *chart,
                          const ChartStockAxis::Range &stock,
                          uint8_t vertical_divisions,
                          GraphAxisRange &out);
    // Puts back the chart's edges the value labels moved, if they did.
    void restore_chart_frame(lv_obj_t *chart);
    void follow_chart_frame(lv_obj_t *chart);
    bool apply_value_axis(lv_obj_t *chart,
                          float low,
                          float high,
                          const ChartValueAxis::Limits &limits,
                          const char *unit,
                          uint8_t vertical_divisions,
                          GraphAxisRange &out);
    bool chart_frame(lv_obj_t *chart, ChartAxisView::Frame &out);
    void pin_graph_tags(lv_obj_t *chart, lv_obj_t *label_min, lv_obj_t *label_now, lv_obj_t *label_max);
    void pin_temperature_tags(bool outdoor);
    void release_value_axis_objects();
    uint16_t humidity_graph_points() const;
    uint16_t voc_graph_points() const;
    uint16_t nox_graph_points() const;
    uint16_t optional_gas_graph_points() const;
    uint16_t hcho_graph_points() const;
    uint16_t co2_graph_points() const;
    uint16_t co_graph_points() const;
    uint16_t pm05_graph_points() const;
    uint16_t pm25_4_graph_points() const;
    uint16_t pm1_10_graph_points() const;
    uint16_t pressure_graph_points() const;
    SensorGraphProfile build_temperature_graph_profile() const;
    lv_color_t resolve_graph_zone_color(GraphZoneTone tone, lv_color_t chart_bg);
    void apply_temperature_graph_theme(const SensorGraphProfile &profile);
    void update_temperature_info_graph();
    void update_humidity_info_graph();
    void update_voc_info_graph();
    void update_nox_info_graph();
    void update_optional_gas_info_graph();
    void update_hcho_info_graph();
    void update_co2_info_graph();
    void update_co_info_graph();
    void update_pm05_info_graph();
    void update_pm25_4_info_graph();
    void update_pm1_10_info_graph();
    void update_pressure_info_graph();
    void ensure_temperature_graph_overlays();
    void update_temperature_graph_overlays(const SensorGraphProfile &profile,
                                           bool has_values,
                                           float min_temp,
                                           float max_temp,
                                           float latest_temp,
                                           const GraphSeriesStats *outdoor);
    void update_temp_outdoor_tags(const SensorGraphProfile &profile, const GraphSeriesStats *outdoor);
    // Value scale off: the stock chips, each showing both lines' values.
    void set_temp_stat_chips(const SensorGraphProfile &profile,
                             bool has_values,
                             float min_temp,
                             float max_temp,
                             float latest_temp,
                             const GraphSeriesStats &outdoor);
    void ensure_temperature_zone_overlay();
    void update_temperature_zone_overlay(const SensorGraphProfile &profile, float y_min_display, float y_max_display);
    void ensure_graph_time_labels(lv_obj_t *graph_container, lv_obj_t *chart, lv_obj_t **labels, uint8_t label_count);
    void update_graph_time_labels(lv_obj_t *graph_container,
                                  lv_obj_t *chart,
                                  lv_obj_t **labels,
                                  uint8_t label_count,
                                  uint16_t points,
                                  bool clear_when_points_lt_two = false,
                                  bool chart_layout_before_position = false,
                                  bool move_foreground_after_position = true);
    // A chart tag's padding above and below its text, and its border
    // (create_graph_tag).
    static constexpr int32_t kGraphTagPadY = 3;
    static constexpr int32_t kGraphTagBorder = 1;
    // A tag's solid background: tint at 70 % over what the chart shows.
    static lv_color_t solid_tag_bg(lv_obj_t *chart, lv_color_t tint);
    // A tag's background in tint: solid (solid_tag_bg) with the value scale
    // on, the stock 70 % see-through with it off.
    void set_graph_tag_bg(lv_obj_t *chart, lv_obj_t *tag, lv_color_t tint);
    static lv_obj_t *create_graph_tag(lv_obj_t *chart);
    // One rounded badge label inside a chart (the MIN/NOW/MAX values, the legend).
    static void ensure_graph_badge(lv_obj_t *chart, lv_obj_t *&label, lv_align_t align, lv_coord_t x_ofs,
                                   lv_coord_t y_ofs);
    void ensure_graph_stat_overlays(lv_obj_t *chart, lv_obj_t *&label_min, lv_obj_t *&label_now, lv_obj_t *&label_max);
    void style_graph_stat_overlays(lv_obj_t *chart, lv_obj_t *label_min, lv_obj_t *label_now, lv_obj_t *label_max);
    void update_graph_stat_overlay_labels(lv_obj_t *chart,
                                          lv_obj_t *&label_min,
                                          lv_obj_t *&label_now,
                                          lv_obj_t *&label_max,
                                          bool has_values,
                                          float min_value,
                                          float max_value,
                                          float latest_value,
                                          const char *min_format,
                                          const char *now_format,
                                          const char *max_format);
    void ensure_graph_zone_overlay(lv_obj_t *graph_container,
                                   lv_obj_t *chart,
                                   lv_obj_t *&overlay,
                                   lv_obj_t **bands,
                                   uint8_t band_count);
    void update_graph_zone_overlay(lv_obj_t *chart,
                                   lv_obj_t *overlay,
                                   lv_obj_t **bands,
                                   uint8_t band_count,
                                   const float *zone_bounds,
                                   const GraphZoneTone *zone_tones,
                                   uint8_t zone_count,
                                   float y_min_display,
                                   float y_max_display);
    void ensure_temperature_time_labels();
    void update_temperature_time_labels();
    void ensure_humidity_graph_overlays();
    void update_humidity_graph_overlays(bool has_values,
                                        float min_humidity,
                                        float max_humidity,
                                        float latest_humidity);
    void ensure_humidity_zone_overlay();
    void update_humidity_zone_overlay(float y_min_display, float y_max_display);
    void ensure_humidity_time_labels();
    void update_humidity_time_labels();
    void ensure_voc_graph_overlays();
    void update_voc_graph_overlays(bool has_values,
                                   float min_voc,
                                   float max_voc,
                                   float latest_voc);
    void ensure_voc_zone_overlay();
    void update_voc_zone_overlay(float y_min_display, float y_max_display);
    void ensure_voc_time_labels();
    void update_voc_time_labels();
    void ensure_nox_graph_overlays();
    void update_nox_graph_overlays(bool has_values,
                                   float min_nox,
                                   float max_nox,
                                   float latest_nox);
    void ensure_nox_zone_overlay();
    void update_nox_zone_overlay(float y_min_display, float y_max_display);
    void ensure_nox_time_labels();
    void update_nox_time_labels();
    void ensure_optional_gas_graph_overlays();
    void update_optional_gas_graph_overlays(bool has_values,
                                            float min_ppm,
                                            float max_ppm,
                                            float latest_ppm);
    void ensure_optional_gas_zone_overlay();
    void update_optional_gas_zone_overlay(float y_min_display, float y_max_display);
    void ensure_optional_gas_time_labels();
    void update_optional_gas_time_labels();
    void ensure_hcho_graph_overlays();
    void update_hcho_graph_overlays(bool has_values,
                                    float min_hcho,
                                    float max_hcho,
                                    float latest_hcho);
    void ensure_hcho_zone_overlay();
    void update_hcho_zone_overlay(float y_min_display, float y_max_display);
    void ensure_hcho_time_labels();
    void update_hcho_time_labels();
    void ensure_co2_graph_overlays();
    void update_co2_graph_overlays(bool has_values,
                                   float min_co2,
                                   float max_co2,
                                   float latest_co2);
    void ensure_co2_zone_overlay();
    void update_co2_zone_overlay(float y_min_display, float y_max_display);
    void ensure_co2_time_labels();
    void update_co2_time_labels();
    void ensure_co_graph_overlays();
    void update_co_graph_overlays(bool has_values,
                                  float min_co,
                                  float max_co,
                                  float latest_co);
    void ensure_co_zone_overlay();
    void update_co_zone_overlay(float y_min_display, float y_max_display);
    void ensure_co_time_labels();
    void update_co_time_labels();
    void ensure_pm05_graph_overlays();
    void update_pm05_graph_overlays(bool has_values,
                                    float min_value,
                                    float max_value,
                                    float latest_value);
    void ensure_pm05_zone_overlay();
    void update_pm05_zone_overlay(float y_min_display, float y_max_display);
    void ensure_pm05_time_labels();
    void update_pm05_time_labels();
    void ensure_pm25_4_graph_overlays();
    void update_pm25_4_graph_overlays(bool has_values,
                                      float min_value,
                                      float max_value,
                                      float latest_value);
    void ensure_pm25_4_zone_overlay();
    void update_pm25_4_zone_overlay(float y_min_display, float y_max_display);
    void ensure_pm25_4_time_labels();
    void update_pm25_4_time_labels();
    void ensure_pm1_10_graph_overlays();
    void update_pm1_10_graph_overlays(bool has_values,
                                      float min_value,
                                      float max_value,
                                      float latest_value);
    void ensure_pm1_10_zone_overlay();
    void update_pm1_10_zone_overlay(float y_min_display, float y_max_display);
    void ensure_pm1_10_time_labels();
    void update_pm1_10_time_labels();
    void ensure_pressure_graph_overlays();
    void update_pressure_graph_overlays(bool has_values,
                                        float min_pressure,
                                        float max_pressure,
                                        float latest_pressure);
    void ensure_pressure_time_labels();
    void update_pressure_time_labels();
    void release_all_sensor_graph_runtime_objects();
    bool should_refresh_active_graph(InfoSensor sensor, TempGraphRange range, uint16_t points);
    void mark_active_graph_refreshed(InfoSensor sensor, TempGraphRange range, uint16_t points);
    void invalidate_active_graph_refresh_cache();
    uint32_t active_graph_theme_signature();
    uint16_t temperature_graph_points() const;
    void update_sensor_cards(const AirQuality &aq, bool gas_warmup, bool show_co2_bar);
    void update_settings_header();
    void update_theme_custom_info(bool presets);
    void update_web_page_panel();
    void update_status_message(uint32_t now_ms, bool gas_warmup);
    void update_diag_log_ui();
    void update_clock_labels();
    void update_date_format_button();
    void apply_contextual_date_format_default(Config::Language previous_language,
                                              bool previous_units_c);
    bool pressure_altitude_is_set() const;
    int pressure_altitude_meters() const;
    float pressure_absolute_to_msl_hpa(float pressure_hpa, int altitude_m) const;
    float pressure_delta_to_msl_hpa(float pressure_delta_hpa) const;
    float pressure_hpa_to_display_units(float pressure_hpa) const;
    float pressure_to_display(float pressure_hpa) const;
    float pressure_delta_to_display(float pressure_delta_hpa) const;
    const char *pressure_display_unit() const;
    bool pressure_display_uses_inhg() const { return !temp_units_c; }
    bool co2_calib_confirm_visible() const;
    bool co2_calib_confirm_interactive() const;
    void set_co2_calib_confirm_visible(bool visible);
    void set_co2_calib_progress_visible(bool visible);
    void set_co2_asc_progress_visible(bool visible, bool enabling);
    void sync_co2_asc_toggle_ui();
    void update_co2_calib_overlay_ui();
    void clear_co2_calib_overlay_timer();
    void arm_co2_calib_overlay_autohide(uint32_t delay_ms);
    void flush_ui_now();
    void reset_pressure_altitude_pending();
    void set_pressure_altitude_overlay_visible(bool visible);
    void sync_pressure_altitude_ui();
    void update_pressure_altitude_preview();
    void style_accent_button(lv_obj_t *btn, lv_obj_t *label, lv_color_t accent);
    void nudge_pressure_altitude(int delta_m);
    void apply_pressure_altitude_setting();
    void update_datetime_ui();
    void update_rtc_detection_ui();
    void update_settings_texts();
    void update_main_texts();
    void update_sensor_info_texts();
    void update_confirm_texts();
    void update_wifi_texts();
    void update_mqtt_texts();
    void update_datetime_texts();
    void update_theme_texts();
    void update_auto_night_texts();
    void update_backlight_texts();
    void update_co2_calib_texts();
    void update_fw_update_texts();
    void update_fw_update_ui();
    void update_diag_texts();
    void update_boot_diag_texts();
    void update_dac_ui(uint32_t now_ms);
    void update_dac_texts();
    void update_led_indicators();
    void update_co2_bar(int co2, bool valid);
    void sync_co2_marker_border();
    void init_ui_defaults();
    void set_visible(lv_obj_t *obj, bool visible);
    void hide_all_sensor_info_containers();
    bool settings_has_unsaved_changes() const;
    bool datetime_has_unsaved_changes() const;
    bool save_datetime_form();
    void mark_datetime_edited();
    const char *back_button_label(bool has_unsaved_changes) const;
    void sync_back_button_label(lv_obj_t *label, bool has_unsaved_changes);

    void safe_label_set_text(lv_obj_t *obj, const char *new_text);
    void safe_label_set_text_static(lv_obj_t *obj, const char *new_text);
    void update_qrcode_if_needed(lv_obj_t *obj, const char *text, char *cache, size_t cache_size);
    void reset_dynamic_url_caches();
    void open_rtc_detection_overlay();
    void close_rtc_detection_overlay();
    bool rtc_detection_overlay_visible() const;
    void set_rtc_detection_pending_mode(Config::RtcMode mode);
    lv_color_t color_inactive();
    lv_color_t color_green();
    lv_color_t color_yellow();
    lv_color_t color_orange();
    lv_color_t color_red();
    lv_color_t color_blue();
    lv_color_t color_card_border();
    lv_color_t color_card_background();
    lv_color_t getTempColor(float t);
    lv_color_t getHumidityColor(float h);
    lv_color_t getAbsoluteHumidityColor(float ah);
    lv_color_t getDewPointColor(float dew_c);
    lv_color_t getCO2Color(int co2);
    lv_color_t getCOColor(float co_ppm);
    lv_color_t getPM05Color(float pm);
    lv_color_t getPM25Color(float pm);
    lv_color_t getPM4Color(float pm);
    lv_color_t getPM10Color(float pm);
    lv_color_t getPM1Color(float pm);
    lv_color_t getPressureDeltaColor(float delta, bool valid, bool is24h);
    lv_color_t getVOCColor(int voc);
    lv_color_t getNOxColor(int nox);
    lv_color_t getOptionalGasColor(DfrOptionalGasSensor::OptionalGasType type,
                                   float ppm,
                                   bool valid);
    lv_color_t getHCHOColor(float hcho_ppb, bool valid);
    AirQuality getAirQuality(const SensorData &data);
    bool has_poor_gas_background_alert();
    bool has_high_co2_background_alert();
    void update_main_screen_background_alert();
    void sync_display_threshold_revision();
    void sync_display_threshold_labels();
    lv_color_t color_for_display_band(DisplayThresholds::Band band);
    lv_color_t blink_red(lv_color_t color);
    lv_color_t night_alert_color(lv_color_t color);
    lv_color_t alert_color_for_mode(lv_color_t color);
    void compute_header_style(const AirQuality &aq,
                              uint8_t status_severity,
                              bool co_alert_active,
                              lv_color_t &color,
                              lv_opa_t &shadow_opa);
    void compute_status_summary(bool gas_warmup, bool &co_alert_active, uint8_t &max_severity) const;
    lv_color_t active_text_color();

    void sync_wifi_toggle_state();
    void sync_mqtt_toggle_state();
    void sync_alert_blink_toggle_state();
    void sync_auto_dim_button_state();
    void sync_backlight_settings_button_state();
    void sync_night_mode_toggle_ui();

    void apply_toggle_style(lv_obj_t *btn);
    void set_dot_color(lv_obj_t *obj, lv_color_t color);
    void set_chip_color(lv_obj_t *obj, lv_color_t color);
    void set_button_enabled(lv_obj_t *btn, bool enabled);
    void confirm_show(ConfirmAction action);
    void confirm_hide();

    void night_mode_on_enter();
    void night_mode_on_exit();
    void set_night_mode_state(bool enabled, bool save_pref);
    void apply_pending_screen_now_from_web();

    void mqtt_apply_pending();
    void bind_screen_events_once(int screen_id);
    void bind_available_events(int screen_id);
    void apply_toggle_styles_for_available_objects(int screen_id);
    void apply_checked_states_for_available_objects(int screen_id);
    void init_theme_controls_if_available();

    void on_settings_event(lv_event_t *e);
    void on_back_event(lv_event_t *e);
    void on_about_event(lv_event_t *e);
    void on_about_back_event(lv_event_t *e);
    void on_web_page_event(lv_event_t *e);
    void on_web_page_back_event(lv_event_t *e);
    void on_wifi_settings_event(lv_event_t *e);
    void on_wifi_back_event(lv_event_t *e);
    void on_mqtt_settings_event(lv_event_t *e);
    void on_mqtt_back_event(lv_event_t *e);
    void on_theme_color_event(lv_event_t *e);
    void on_theme_back_event(lv_event_t *e);
    void on_theme_tab_event(lv_event_t *e);
    void on_theme_swatch_event(lv_event_t *e);
    void on_screen_flip_180_event(lv_event_t *e);
    void on_wifi_toggle_event(lv_event_t *e);
    void on_mqtt_toggle_event(lv_event_t *e);
    void on_mqtt_reconnect_event(lv_event_t *e);
    void on_wifi_reconnect_event(lv_event_t *e);
    void on_wifi_start_ap_event(lv_event_t *e);
    void on_wifi_forget_event(lv_event_t *e);
    void on_head_status_event(lv_event_t *e);
    void on_auto_night_settings_event(lv_event_t *e);
    void on_auto_night_back_event(lv_event_t *e);
    void on_auto_night_toggle_event(lv_event_t *e);
    void on_auto_night_start_hours_minus_event(lv_event_t *e);
    void on_auto_night_start_hours_plus_event(lv_event_t *e);
    void on_auto_night_start_minutes_minus_event(lv_event_t *e);
    void on_auto_night_start_minutes_plus_event(lv_event_t *e);
    void on_auto_night_end_hours_minus_event(lv_event_t *e);
    void on_auto_night_end_hours_plus_event(lv_event_t *e);
    void on_auto_night_end_minutes_minus_event(lv_event_t *e);
    void on_auto_night_end_minutes_plus_event(lv_event_t *e);
    void on_confirm_ok_event(lv_event_t *e);
    void on_confirm_cancel_event(lv_event_t *e);
    void on_night_mode_event(lv_event_t *e);
    void on_units_c_f_event(lv_event_t *e);
    void on_time_format_toggle_event(lv_event_t *e);
    void on_date_format_event(lv_event_t *e);
    void on_led_indicators_event(lv_event_t *e);
    void on_alert_blink_event(lv_event_t *e);
    void on_co2_calib_event(lv_event_t *e);
    void on_co2_calib_back_event(lv_event_t *e);
    void on_co2_calib_asc_event(lv_event_t *e);
    void on_co2_calib_start_event(lv_event_t *e);
    void on_co2_calib_confirm_ok_event(lv_event_t *e);
    void on_co2_calib_confirm_cancel_event(lv_event_t *e);
    void on_time_date_event(lv_event_t *e);
    void on_backlight_settings_event(lv_event_t *e);
    void on_backlight_back_event(lv_event_t *e);
    void on_backlight_schedule_toggle_event(lv_event_t *e);
    void on_backlight_alarm_wake_event(lv_event_t *e);
    void on_backlight_preset_always_on_event(lv_event_t *e);
    void on_backlight_preset_30s_event(lv_event_t *e);
    void on_backlight_preset_1m_event(lv_event_t *e);
    void on_backlight_sleep_hours_minus_event(lv_event_t *e);
    void on_backlight_sleep_hours_plus_event(lv_event_t *e);
    void on_backlight_sleep_minutes_minus_event(lv_event_t *e);
    void on_backlight_sleep_minutes_plus_event(lv_event_t *e);
    void on_backlight_wake_hours_minus_event(lv_event_t *e);
    void on_backlight_wake_hours_plus_event(lv_event_t *e);
    void on_backlight_wake_minutes_minus_event(lv_event_t *e);
    void on_backlight_wake_minutes_plus_event(lv_event_t *e);
    void on_language_event(lv_event_t *e);
    void on_datetime_back_event(lv_event_t *e);
    void on_datetime_apply_event(lv_event_t *e);
    void on_rtc_status_event(lv_event_t *e);
    void on_rtc_detection_auto_event(lv_event_t *e);
    void on_rtc_detection_pcf8523_event(lv_event_t *e);
    void on_rtc_detection_ds3231_event(lv_event_t *e);
    void on_ntp_toggle_event(lv_event_t *e);
    void on_tz_plus_event(lv_event_t *e);
    void on_tz_minus_event(lv_event_t *e);
    void on_set_time_hours_minus_event(lv_event_t *e);
    void on_set_time_hours_plus_event(lv_event_t *e);
    void on_set_time_minutes_minus_event(lv_event_t *e);
    void on_set_time_minutes_plus_event(lv_event_t *e);
    void on_set_date_day_minus_event(lv_event_t *e);
    void on_set_date_day_plus_event(lv_event_t *e);
    void on_set_date_month_minus_event(lv_event_t *e);
    void on_set_date_month_plus_event(lv_event_t *e);
    void on_set_date_year_minus_event(lv_event_t *e);
    void on_set_date_year_plus_event(lv_event_t *e);
    void on_restart_event(lv_event_t *e);
    void on_factory_reset_event(lv_event_t *e);
    void on_fw_update_allow_event(lv_event_t *e);
    void on_fw_update_deny_event(lv_event_t *e);
    void on_voc_reset_event(lv_event_t *e);
    void on_card_temp_event(lv_event_t *e);
    void on_card_voc_event(lv_event_t *e);
    void on_card_nox_event(lv_event_t *e);
    void on_card_voc_nox_event(lv_event_t *e);
    void on_card_hcho_event(lv_event_t *e);
    void on_card_co2_event(lv_event_t *e);
    void on_card_hum_event(lv_event_t *e);
    void on_rh_info_event(lv_event_t *e);
    void on_ah_info_event(lv_event_t *e);
    void on_mr_info_event(lv_event_t *e);
    void on_dp_info_event(lv_event_t *e);
    void on_info_graph_event(lv_event_t *e);
    void on_temp_range_1h_event(lv_event_t *e);
    void on_temp_range_3h_event(lv_event_t *e);
    void on_temp_range_24h_event(lv_event_t *e);
    void on_rh_range_1h_event(lv_event_t *e);
    void on_rh_range_3h_event(lv_event_t *e);
    void on_rh_range_24h_event(lv_event_t *e);
    void on_voc_range_1h_event(lv_event_t *e);
    void on_voc_range_3h_event(lv_event_t *e);
    void on_voc_range_24h_event(lv_event_t *e);
    void on_nox_range_1h_event(lv_event_t *e);
    void on_nox_range_3h_event(lv_event_t *e);
    void on_nox_range_24h_event(lv_event_t *e);
    void on_optional_gas_range_1h_event(lv_event_t *e);
    void on_optional_gas_range_3h_event(lv_event_t *e);
    void on_optional_gas_range_24h_event(lv_event_t *e);
    void on_hcho_range_1h_event(lv_event_t *e);
    void on_hcho_range_3h_event(lv_event_t *e);
    void on_hcho_range_24h_event(lv_event_t *e);
    void on_co2_range_1h_event(lv_event_t *e);
    void on_co2_range_3h_event(lv_event_t *e);
    void on_co2_range_24h_event(lv_event_t *e);
    void on_pm05_range_1h_event(lv_event_t *e);
    void on_pm05_range_3h_event(lv_event_t *e);
    void on_pm05_range_24h_event(lv_event_t *e);
    void on_pm25_4_range_1h_event(lv_event_t *e);
    void on_pm25_4_range_3h_event(lv_event_t *e);
    void on_pm25_4_range_24h_event(lv_event_t *e);
    void on_pm1_10_range_1h_event(lv_event_t *e);
    void on_pm1_10_range_3h_event(lv_event_t *e);
    void on_pm1_10_range_24h_event(lv_event_t *e);
    void on_co_range_1h_event(lv_event_t *e);
    void on_co_range_3h_event(lv_event_t *e);
    void on_co_range_24h_event(lv_event_t *e);
    void on_pressure_range_1h_event(lv_event_t *e);
    void on_pressure_range_3h_event(lv_event_t *e);
    void on_pressure_range_24h_event(lv_event_t *e);
    void on_pm25_info_event(lv_event_t *e);
    void on_pm4_info_event(lv_event_t *e);
    void on_pm10_info_event(lv_event_t *e);
    void on_pm1_info_event(lv_event_t *e);
    void on_card_pm05_event(lv_event_t *e);
    void on_card_pm25_event(lv_event_t *e);
    void on_card_pm10_event(lv_event_t *e);
    void on_card_co_event(lv_event_t *e);
    void on_card_pressure_event(lv_event_t *e);
    void on_pressure_3h_info_event(lv_event_t *e);
    void on_pressure_24h_info_event(lv_event_t *e);
    void on_sensors_info_back_event(lv_event_t *e);
    void on_set_altitude_event(lv_event_t *e);
    void on_altitude_plus_100_event(lv_event_t *e);
    void on_altitude_plus_10_event(lv_event_t *e);
    void on_altitude_plus_1_event(lv_event_t *e);
    void on_altitude_minus_1_event(lv_event_t *e);
    void on_altitude_minus_10_event(lv_event_t *e);
    void on_altitude_minus_100_event(lv_event_t *e);
    void on_altitude_apply_event(lv_event_t *e);
    void on_temp_offset_minus(lv_event_t *e);
    void on_temp_offset_plus(lv_event_t *e);
    void on_hum_offset_minus(lv_event_t *e);
    void on_hum_offset_plus(lv_event_t *e);
    void on_diag_event(lv_event_t *e);
    void on_diag_clear_event(lv_event_t *e);
    void on_diag_back_event(lv_event_t *e);
    void on_boot_diag_continue(lv_event_t *e);
    void on_boot_diag_errors(lv_event_t *e);
    void on_dac_settings_event(lv_event_t *e);
    void on_dac_settings_back_event(lv_event_t *e);
    void on_dac_manual_on_event(lv_event_t *e);
    void on_dac_auto_on_event(lv_event_t *e);
    void on_dac_manual_level_event(lv_event_t *e);
    void on_dac_manual_timer_event(lv_event_t *e);
    void on_dac_manual_start_event(lv_event_t *e);
    void on_dac_manual_stop_event(lv_event_t *e);
    void on_dac_manual_auto_event(lv_event_t *e);
    void on_dac_auto_start_event(lv_event_t *e);
    void on_dac_auto_stop_event(lv_event_t *e);

    static void on_settings_event_cb(lv_event_t *e);
    static void on_back_event_cb(lv_event_t *e);
    static void on_about_event_cb(lv_event_t *e);
    static void on_about_back_event_cb(lv_event_t *e);
    static void on_web_page_event_cb(lv_event_t *e);
    static void on_web_page_back_event_cb(lv_event_t *e);
    static void on_wifi_settings_event_cb(lv_event_t *e);
    static void on_wifi_back_event_cb(lv_event_t *e);
    static void on_mqtt_settings_event_cb(lv_event_t *e);
    static void on_mqtt_back_event_cb(lv_event_t *e);
    static void on_theme_color_event_cb(lv_event_t *e);
    static void on_theme_back_event_cb(lv_event_t *e);
    static void on_theme_tab_event_cb(lv_event_t *e);
    static void on_theme_swatch_event_cb(lv_event_t *e);
    static void on_screen_flip_180_event_cb(lv_event_t *e);
    static void on_wifi_toggle_event_cb(lv_event_t *e);
    static void on_mqtt_toggle_event_cb(lv_event_t *e);
    static void on_mqtt_reconnect_event_cb(lv_event_t *e);
    static void on_wifi_reconnect_event_cb(lv_event_t *e);
    static void on_wifi_start_ap_event_cb(lv_event_t *e);
    static void on_wifi_forget_event_cb(lv_event_t *e);
    static void on_head_status_event_cb(lv_event_t *e);
    static void on_auto_night_settings_event_cb(lv_event_t *e);
    static void on_auto_night_back_event_cb(lv_event_t *e);
    static void on_auto_night_toggle_event_cb(lv_event_t *e);
    static void on_auto_night_start_hours_minus_event_cb(lv_event_t *e);
    static void on_auto_night_start_hours_plus_event_cb(lv_event_t *e);
    static void on_auto_night_start_minutes_minus_event_cb(lv_event_t *e);
    static void on_auto_night_start_minutes_plus_event_cb(lv_event_t *e);
    static void on_auto_night_end_hours_minus_event_cb(lv_event_t *e);
    static void on_auto_night_end_hours_plus_event_cb(lv_event_t *e);
    static void on_auto_night_end_minutes_minus_event_cb(lv_event_t *e);
    static void on_auto_night_end_minutes_plus_event_cb(lv_event_t *e);
    static void on_confirm_ok_event_cb(lv_event_t *e);
    static void on_confirm_cancel_event_cb(lv_event_t *e);
    static void on_night_mode_event_cb(lv_event_t *e);
    static void on_units_c_f_event_cb(lv_event_t *e);
    static void on_time_format_toggle_event_cb(lv_event_t *e);
    static void on_date_format_event_cb(lv_event_t *e);
    static void on_led_indicators_event_cb(lv_event_t *e);
    static void on_alert_blink_event_cb(lv_event_t *e);
    static void on_co2_calib_event_cb(lv_event_t *e);
    static void on_co2_calib_back_event_cb(lv_event_t *e);
    static void on_co2_calib_asc_event_cb(lv_event_t *e);
    static void on_co2_calib_start_event_cb(lv_event_t *e);
    static void on_co2_calib_confirm_ok_event_cb(lv_event_t *e);
    static void on_co2_calib_confirm_cancel_event_cb(lv_event_t *e);
    static void co2_calib_overlay_timer_cb(lv_timer_t *timer);
    static void on_time_date_event_cb(lv_event_t *e);
    static void on_backlight_settings_event_cb(lv_event_t *e);
    static void on_backlight_back_event_cb(lv_event_t *e);
    static void on_backlight_schedule_toggle_event_cb(lv_event_t *e);
    static void on_backlight_alarm_wake_event_cb(lv_event_t *e);
    static void on_backlight_preset_always_on_event_cb(lv_event_t *e);
    static void on_backlight_preset_30s_event_cb(lv_event_t *e);
    static void on_backlight_preset_1m_event_cb(lv_event_t *e);
    static void on_backlight_sleep_hours_minus_event_cb(lv_event_t *e);
    static void on_backlight_sleep_hours_plus_event_cb(lv_event_t *e);
    static void on_backlight_sleep_minutes_minus_event_cb(lv_event_t *e);
    static void on_backlight_sleep_minutes_plus_event_cb(lv_event_t *e);
    static void on_backlight_wake_hours_minus_event_cb(lv_event_t *e);
    static void on_backlight_wake_hours_plus_event_cb(lv_event_t *e);
    static void on_backlight_wake_minutes_minus_event_cb(lv_event_t *e);
    static void on_backlight_wake_minutes_plus_event_cb(lv_event_t *e);
    static void on_language_event_cb(lv_event_t *e);
    static void on_datetime_back_event_cb(lv_event_t *e);
    static void on_datetime_apply_event_cb(lv_event_t *e);
    static void on_rtc_status_event_cb(lv_event_t *e);
    static void on_rtc_detection_auto_event_cb(lv_event_t *e);
    static void on_rtc_detection_pcf8523_event_cb(lv_event_t *e);
    static void on_rtc_detection_ds3231_event_cb(lv_event_t *e);
    static void on_ntp_toggle_event_cb(lv_event_t *e);
    static void on_tz_plus_event_cb(lv_event_t *e);
    static void on_tz_minus_event_cb(lv_event_t *e);
    static void on_set_time_hours_minus_event_cb(lv_event_t *e);
    static void on_set_time_hours_plus_event_cb(lv_event_t *e);
    static void on_set_time_minutes_minus_event_cb(lv_event_t *e);
    static void on_set_time_minutes_plus_event_cb(lv_event_t *e);
    static void on_set_date_day_minus_event_cb(lv_event_t *e);
    static void on_set_date_day_plus_event_cb(lv_event_t *e);
    static void on_set_date_month_minus_event_cb(lv_event_t *e);
    static void on_set_date_month_plus_event_cb(lv_event_t *e);
    static void on_set_date_year_minus_event_cb(lv_event_t *e);
    static void on_set_date_year_plus_event_cb(lv_event_t *e);
    static void on_restart_event_cb(lv_event_t *e);
    static void on_factory_reset_event_cb(lv_event_t *e);
    static void on_fw_update_allow_event_cb(lv_event_t *e);
    static void on_fw_update_deny_event_cb(lv_event_t *e);
    static void on_voc_reset_event_cb(lv_event_t *e);
    static void on_card_temp_event_cb(lv_event_t *e);
    static void on_card_voc_event_cb(lv_event_t *e);
    static void on_card_nox_event_cb(lv_event_t *e);
    static void on_card_voc_nox_event_cb(lv_event_t *e);
    static void on_card_hcho_event_cb(lv_event_t *e);
    static void on_card_co2_event_cb(lv_event_t *e);
    static void on_card_hum_event_cb(lv_event_t *e);
    static void on_rh_info_event_cb(lv_event_t *e);
    static void on_ah_info_event_cb(lv_event_t *e);
    static void on_mr_info_event_cb(lv_event_t *e);
    static void on_dp_info_event_cb(lv_event_t *e);
    static void on_info_graph_event_cb(lv_event_t *e);
    static void on_temp_range_1h_event_cb(lv_event_t *e);
    static void on_temp_range_3h_event_cb(lv_event_t *e);
    static void on_temp_range_24h_event_cb(lv_event_t *e);
    static void on_long_range_event_cb(lv_event_t *e);
    static void on_chart_period_prev_event_cb(lv_event_t *e);
    static void on_info_chart_long_press_event_cb(lv_event_t *e);
    static void on_info_chart_tap_event_cb(lv_event_t *e);
    static void on_multi_chart_back_event_cb(lv_event_t *e);
    static void on_multi_chart_range_event_cb(lv_event_t *e);
    static void on_multi_chart_lines_event_cb(lv_event_t *e);
    static void on_multi_chart_row_event_cb(lv_event_t *e);
    static void on_multi_chart_chip_event_cb(lv_event_t *e);
    static void on_multi_chart_period_prev_event_cb(lv_event_t *e);
    static void on_multi_chart_period_next_event_cb(lv_event_t *e);
    static void on_chart_period_next_event_cb(lv_event_t *e);
    static void on_rh_range_1h_event_cb(lv_event_t *e);
    static void on_rh_range_3h_event_cb(lv_event_t *e);
    static void on_rh_range_24h_event_cb(lv_event_t *e);
    static void on_voc_range_1h_event_cb(lv_event_t *e);
    static void on_voc_range_3h_event_cb(lv_event_t *e);
    static void on_voc_range_24h_event_cb(lv_event_t *e);
    static void on_nox_range_1h_event_cb(lv_event_t *e);
    static void on_nox_range_3h_event_cb(lv_event_t *e);
    static void on_nox_range_24h_event_cb(lv_event_t *e);
    static void on_optional_gas_range_1h_event_cb(lv_event_t *e);
    static void on_optional_gas_range_3h_event_cb(lv_event_t *e);
    static void on_optional_gas_range_24h_event_cb(lv_event_t *e);
    static void on_hcho_range_1h_event_cb(lv_event_t *e);
    static void on_hcho_range_3h_event_cb(lv_event_t *e);
    static void on_hcho_range_24h_event_cb(lv_event_t *e);
    static void on_co2_range_1h_event_cb(lv_event_t *e);
    static void on_co2_range_3h_event_cb(lv_event_t *e);
    static void on_co2_range_24h_event_cb(lv_event_t *e);
    static void on_pm05_range_1h_event_cb(lv_event_t *e);
    static void on_pm05_range_3h_event_cb(lv_event_t *e);
    static void on_pm05_range_24h_event_cb(lv_event_t *e);
    static void on_pm25_4_range_1h_event_cb(lv_event_t *e);
    static void on_pm25_4_range_3h_event_cb(lv_event_t *e);
    static void on_pm25_4_range_24h_event_cb(lv_event_t *e);
    static void on_pm1_10_range_1h_event_cb(lv_event_t *e);
    static void on_pm1_10_range_3h_event_cb(lv_event_t *e);
    static void on_pm1_10_range_24h_event_cb(lv_event_t *e);
    static void on_co_range_1h_event_cb(lv_event_t *e);
    static void on_co_range_3h_event_cb(lv_event_t *e);
    static void on_co_range_24h_event_cb(lv_event_t *e);
    static void on_pressure_range_1h_event_cb(lv_event_t *e);
    static void on_pressure_range_3h_event_cb(lv_event_t *e);
    static void on_pressure_range_24h_event_cb(lv_event_t *e);
    static void on_pm25_info_event_cb(lv_event_t *e);
    static void on_pm4_info_event_cb(lv_event_t *e);
    static void on_pm10_info_event_cb(lv_event_t *e);
    static void on_pm1_info_event_cb(lv_event_t *e);
    static void on_card_pm05_event_cb(lv_event_t *e);
    static void on_card_pm25_event_cb(lv_event_t *e);
    static void on_card_pm10_event_cb(lv_event_t *e);
    static void on_card_co_event_cb(lv_event_t *e);
    static void on_card_pressure_event_cb(lv_event_t *e);
    static void on_pressure_3h_info_event_cb(lv_event_t *e);
    static void on_pressure_24h_info_event_cb(lv_event_t *e);
    static void on_sensors_info_back_event_cb(lv_event_t *e);
    static void on_set_altitude_event_cb(lv_event_t *e);
    static void on_altitude_plus_100_event_cb(lv_event_t *e);
    static void on_altitude_plus_10_event_cb(lv_event_t *e);
    static void on_altitude_plus_1_event_cb(lv_event_t *e);
    static void on_altitude_minus_1_event_cb(lv_event_t *e);
    static void on_altitude_minus_10_event_cb(lv_event_t *e);
    static void on_altitude_minus_100_event_cb(lv_event_t *e);
    static void on_altitude_apply_event_cb(lv_event_t *e);
    static void on_temp_offset_minus_cb(lv_event_t *e);
    static void on_temp_offset_plus_cb(lv_event_t *e);
    static void on_hum_offset_minus_cb(lv_event_t *e);
    static void on_hum_offset_plus_cb(lv_event_t *e);
    static void on_diag_event_cb(lv_event_t *e);
    static void on_diag_clear_event_cb(lv_event_t *e);
    static void on_diag_back_event_cb(lv_event_t *e);
    static void on_boot_diag_continue_cb(lv_event_t *e);
    static void on_boot_diag_errors_cb(lv_event_t *e);
    static void on_dac_settings_event_cb(lv_event_t *e);
    static void on_dac_settings_back_event_cb(lv_event_t *e);
    static void on_dac_manual_on_event_cb(lv_event_t *e);
    static void on_dac_auto_on_event_cb(lv_event_t *e);
    static void on_dac_manual_level_event_cb(lv_event_t *e);
    static void on_dac_manual_timer_event_cb(lv_event_t *e);
    static void on_dac_manual_start_event_cb(lv_event_t *e);
    static void on_dac_manual_stop_event_cb(lv_event_t *e);
    static void on_dac_manual_auto_event_cb(lv_event_t *e);
    static void on_dac_auto_start_event_cb(lv_event_t *e);
    static void on_dac_auto_stop_event_cb(lv_event_t *e);
    static void apply_toggle_style_cb(lv_obj_t *btn);
    static void mqtt_sync_with_wifi_cb();
    static WebUiBridge::ApplyResult applyWebUiSettingsBridge(const WebUiBridge::SettingsUpdate &update,
                                                             void *ctx);
    static WebUiBridge::ApplyResult applyThemePreviewBridge(const WebUiBridge::ThemeUpdate &update,
                                                            void *ctx);
    static WebUiBridge::ApplyResult applyDacActionBridge(const WebUiBridge::DacActionUpdate &update,
                                                         void *ctx);
    static WebUiBridge::ApplyResult applyDacAutoBridge(const WebUiBridge::DacAutoUpdate &update,
                                                       void *ctx);
    static WebUiBridge::ApplyResult applyWifiSaveBridge(const WebUiBridge::WifiSaveUpdate &update,
                                                        void *ctx);
    static WebUiBridge::ApplyResult applyMqttSaveBridge(const WebUiBridge::MqttSaveUpdate &update,
                                                        void *ctx);

    static UiController *instance_;

    StorageManager &storage;
    AuraNetworkManager &networkManager;
    MqttManager &mqttManager;
    ConnectivityRuntime &connectivityRuntime;
    MqttRuntimeState &mqttRuntimeState;
    WebUiBridge &webUiBridge;
    DisplayThresholdManager &displayThresholds;
    NetworkCommandQueue &networkCommandQueue;
    SensorManager &sensorManager;
    ChartsHistory &chartsHistory;
    DailyExtremaHistory &dailyExtremaHistory;
    LongHistory &longHistory;
    WeatherManager &weatherManager;
    TimeManager &timeManager;
    ThemeManager &themeManager;
    BacklightManager &backlightManager;
    NightModeManager &nightModeManager;
    FanControl &fanControl;
    SensorData &currentData;

    bool &night_mode;
    bool &temp_units_c;
    bool &led_indicators_enabled;
    bool &alert_blink_enabled;
    bool &co2_asc_enabled;
    float &temp_offset;
    float &hum_offset;

    bool data_dirty = true;
    bool last_web_backlight_request_pending_ = false;
    bool lvgl_ready = false;
    // One slot per screen id (1.._SCREEN_ID_LAST). UiController.cpp checks this
    // against ScreensEnum at compile time, so a new screen can't be left unbound.
    static constexpr size_t kScreenSlotCount = 18; // screen ids are 1..17
    bool screen_events_bound_[kScreenSlotCount] = {};
    bool theme_events_bound_ = false;
    int pending_screen_id = 0;
    int current_screen_id = 0;
    bool header_status_enabled = true;
    int wifi_icon_state = -1;
    int mqtt_icon_state = -1;
    int wifi_icon_state_main = -1;
    int mqtt_icon_state_main = -1;
    static constexpr size_t kQrUrlCacheSize = 96;
    char web_page_qr_cache_[kQrUrlCacheSize] = {};
    char wifi_portal_qr_cache_[kQrUrlCacheSize] = {};
    char mqtt_portal_qr_cache_[kQrUrlCacheSize] = {};
    char theme_custom_qr_cache_[kQrUrlCacheSize] = {};
    char dac_portal_qr_cache_[kQrUrlCacheSize] = {};
    uint32_t dac_network_ui_signature_ = UINT32_MAX;
    bool clock_ui_dirty = true;
    bool datetime_ui_dirty = true;
    bool web_page_panel_dirty = false;
    bool dac_auto_tab_selected_ = false;
    bool ntp_toggle_syncing = false;
    ConfirmAction confirm_action = CONFIRM_NONE;
    uint32_t last_clock_tick_ms = 0;
    int set_hour = 0;
    int set_minute = 0;
    int set_day = 1;
    int set_month = 1;
    int set_year = 2024;
    bool datetime_changed = false;
    bool datetime_input_error_ = false;
    UiTimeZoneDraft timezone_draft_;
    Config::RtcMode rtc_detection_saved_mode_ = Config::RtcMode::Auto;
    Config::RtcMode rtc_detection_pending_mode_ = Config::RtcMode::Auto;
    bool alert_blink_syncing = false;
    bool alert_blink_before_night = true;
    bool night_blink_restore_pending = false;
    bool night_blink_user_changed = false;
    float temp_offset_saved = 0.0f;
    bool temp_offset_dirty = false;
    bool temp_offset_ui_dirty = false;
    float hum_offset_saved = 0.0f;
    bool hum_offset_dirty = false;
    bool hum_offset_ui_dirty = false;
    Co2CalibOverlayMode co2_calib_overlay_mode_ = Co2CalibOverlayMode::Hidden;
    lv_timer_t *co2_calib_overlay_timer_ = nullptr;
    bool co2_asc_progress_enabling_ = true;
    int pressure_altitude_pending_m_ = Config::PRESSURE_ALTITUDE_DEFAULT_M;
    bool pressure_altitude_overlay_open_ = false;
    Config::Language ui_language = Config::Language::EN;
    Config::DateFormat date_format_ = Config::DateFormat::DMY;
    bool time_format_24h_ = true;
    bool language_dirty = false;
    bool blink_state = true;
    uint32_t last_blink_ms = 0;
    uint32_t last_ui_update_ms = 0;
    uint32_t last_dac_ui_update_ms = 0;
    uint32_t diag_ack_alert_seq_ = 0;
    uint32_t last_diag_log_update_ms = 0;
    uint32_t last_settings_header_update_ms = 0;
    uint32_t last_weather_card_update_ms = 0;
    uint32_t last_ui_tick_ms = 0;
    uint32_t status_msg_last_ms = 0;
    uint32_t status_msg_signature = 0;
    StorageStatusMessage::Message storage_status_msg; // long-term history line of the alert bar
    uint8_t status_msg_index = 0;
    uint8_t status_msg_count = 0;
    uint8_t status_max_severity = 0;
    bool co_status_alert_active = false;
    bool poor_gas_background_alert_active_ = false;
    bool high_co2_background_alert_active_ = false;
    uint32_t display_thresholds_revision_ = UINT32_MAX;
    ConnectivityRuntimeSnapshot connectivity_;
    bool wifi_toggle_syncing_ = false;
    bool mqtt_toggle_syncing_ = false;
    bool wifi_override_active_ = false;
    bool wifi_override_enabled_ = false;
    uint32_t last_lvgl_lock_warn_ms = 0;
    uint16_t lvgl_lock_fail_streak = 0;
    uint32_t lvgl_diag_last_heartbeat_ms = 0;
    uint32_t lvgl_diag_prev_heartbeat_lock_fail_count = 0;
    uint32_t lvgl_diag_prev_heartbeat_touch_err_count = 0;
    uint32_t lvgl_diag_prev_heartbeat_vsync_timeout_count = 0;
    uint32_t lvgl_diag_last_stall_warn_ms = 0;
    bool lvgl_diag_stall_active = false;
    uint32_t lvgl_diag_stall_since_ms = 0;
    bool lvgl_diag_auto_recovery_restart_requested_ = false;
    bool lvgl_diag_auto_recovery_suppressed_ = false;
    bool firmware_update_screen_active_ = false;
    WebUiBridge::FirmwareUpdateScreenMode firmware_update_screen_mode_ =
        WebUiBridge::FirmwareUpdateScreenMode::Hidden;
    OtaUiLineagePolicy::ScreenLineage firmware_update_screen_lineage_{};
    uint32_t firmware_update_confirm_id_ = 0;
    uint32_t firmware_update_autoclose_due_ms_ = 0;
    int firmware_update_return_screen_id_ = 0;
    UiDeferredUnload deferred_unload_;
    bool boot_logo_active = false;
    bool boot_logo_waiting_for_backlight = false;
    uint32_t boot_logo_start_ms = 0;
    bool boot_diag_active = false;
    bool boot_diag_has_error = false;
    uint32_t boot_diag_start_ms = 0;
    uint32_t last_boot_diag_update_ms = 0;
    uint32_t boot_release_at_ms = 0;
    bool boot_ui_released = false;
    InfoSensor info_sensor = INFO_NONE;
    // What the open sensor page's panel shows (chart or text), so a change
    // redraws the chart. The pick itself is saved: ui.info_chart_view.
    bool info_panel_chart_ = false;
    TempGraphRange temp_graph_range_ = TEMP_GRAPH_RANGE_3H;
    // The split temperature card: what is on screen, so it is redrawn only on change.
    bool temp_split_on_ = false;
    UiOutdoorTemp::State outdoor_state_{};
    WeatherManager::Snapshot outdoor_shown_{};
    bool outdoor_units_c_shown_ = true;
    bool outdoor_drawn_ = false;
    bool outdoor_night_shown_ = false;
    UiOutdoorTemp::Dot outdoor_dot_shown_ = UiOutdoorTemp::Dot::Neutral;
    lv_obj_t *temp_chart_legend_ = nullptr;      // INDOOR chip
    lv_obj_t *temp_chart_legend_out_ = nullptr;  // OUTDOOR chip
    TempGraphRange rh_graph_range_ = TEMP_GRAPH_RANGE_3H;
    TempGraphRange voc_graph_range_ = TEMP_GRAPH_RANGE_3H;
    TempGraphRange nox_graph_range_ = TEMP_GRAPH_RANGE_3H;
    TempGraphRange optional_gas_graph_range_ = TEMP_GRAPH_RANGE_3H;
    TempGraphRange hcho_graph_range_ = TEMP_GRAPH_RANGE_3H;
    TempGraphRange co2_graph_range_ = TEMP_GRAPH_RANGE_3H;
    TempGraphRange pm05_graph_range_ = TEMP_GRAPH_RANGE_3H;
    TempGraphRange pm25_4_graph_range_ = TEMP_GRAPH_RANGE_3H;
    TempGraphRange pm1_10_graph_range_ = TEMP_GRAPH_RANGE_3H;
    TempGraphRange co_graph_range_ = TEMP_GRAPH_RANGE_3H;
    TempGraphRange pressure_graph_range_ = TEMP_GRAPH_RANGE_3H;
    InfoSensor graph_refresh_sensor_ = INFO_NONE;
    TempGraphRange graph_refresh_range_ = TEMP_GRAPH_RANGE_3H;
    uint16_t graph_refresh_points_ = 0;
    uint16_t graph_refresh_history_count_ = 0;
    uint32_t graph_refresh_epoch_ = 0;
    bool graph_refresh_units_c_ = true;
    bool graph_refresh_night_mode_ = false;
    uint32_t graph_refresh_theme_sig_ = 0;
    bool graph_refresh_band_ = false;
    bool graph_refresh_axis_ = false;
    uint32_t graph_refresh_last_ms_ = 0;
    lv_obj_t *chart_band_overlay_ = nullptr;
    lv_obj_t *chart_band_chart_ = nullptr;
    std::vector<ChartPlot::Sample> chart_samples_;
    std::vector<int32_t> chart_line_values_;
    struct ChartBandLine {
        lv_chart_series_t *series = nullptr; // its colour; nullptr: no band
        std::vector<ChartBand::Point> points;
        int64_t pos_first = 0;
        int64_t pos_last = 0;
    };
    ChartBandLine chart_bands_[kChartLineCount];
    bool chart_band_error_logged_ = false;
    ChartAxis chart_axis_;
    // The long views: the period on show per long range, and the loaded
    // records, kept until the range, sensor, period or hour (for the period
    // in progress) changes.
    PeriodNav period_navs_[kLongRangeCount];
    struct PeriodChartCache {
        bool loaded = false;
        LongRange range = LongRange::Month;
        int metric = -1;
        uint8_t source = 0;
        int32_t period = 0;
        // A window follows today, so the same period covers other days after
        // midnight: the cache holds for one start only.
        uint32_t start = 0;
        uint32_t hour = 0;
        LongChartSeries::Grid line_grid{};
        LongChartSeries::Grid band_grid{};
        std::vector<ChartPlot::Sample> line;
        std::vector<ChartPlot::Sample> band;
        std::vector<LongChartSeries::Span> band_spans; // each band slot's local day
    };
    PeriodChartCache period_charts_[kChartLineCount];
    // The multi-sensor chart: the selection (kept until reboot or until the
    // fitted optional gas changes), the range, and what the last drawing showed.
    static constexpr uint8_t kMultiAxisLabelCount = MultiChartAxis::kDivisions + 1;
    static constexpr size_t kMultiAxisCount = MultiChartSelection::kMaxUnits;
    MultiChartSelection::Selection multi_selection_;
    bool multi_selection_ready_ = false;
    const char *multi_gas_unit_ = nullptr;
    TempGraphRange multi_range_ = TEMP_GRAPH_RANGE_3H;
    bool multi_lines_open_ = false;
    bool multi_third_unit_ = false; // the last pick was refused: two units are on
    bool multi_dirty_ = true;
    struct MultiChartDrawn {
        bool valid = false;
        uint32_t latest_epoch = 0;
        uint16_t count = 0;
        uint32_t theme = 0;
        bool units_c = true;
    };
    MultiChartDrawn multi_drawn_;
    lv_obj_t *multi_axis_labels_[kMultiAxisCount][kMultiAxisLabelCount] = {};
    lv_obj_t *multi_time_labels_[7] = {};
    std::vector<ChartPlot::Sample> multi_samples_;
    std::vector<int32_t> multi_values_;
    bool multi_outdoor_listed_ = false; // the selection lists the outdoor temperature (weather on)
    // The lines of a Month, Year or All drawing, for the selected series of
    // one window; the samples are in PSRAM (LongChartLoad::Lines).
    struct MultiLongCache {
        bool loaded = false;
        LongRange range = LongRange::Month;
        int32_t period = 0;
        uint32_t start = 0; // a window follows today: one start only
        uint32_t hour = 0;  // the window holding now is read again each hour
        size_t count = 0;
        int metrics[MultiChartSelection::kMaxSeries] = {};
        uint8_t sources[MultiChartSelection::kMaxSeries] = {};
        LongChartLoad::Lines lines;
    };
    MultiLongCache multi_long_;
    lv_obj_t *multi_long_message_ = nullptr;
    lv_obj_t *multi_period_title_ = nullptr;
    lv_obj_t *chart_message_label_ = nullptr;
    ChartHoldHint::Hint chart_hold_hint_;
    lv_obj_t *chart_hold_hint_label_ = nullptr;
    ChartFullScreen::State chart_full_;
    ChartFullScreenView::Saved chart_full_saved_;
    // The humidity row's generated places, read before it first moves
    // anything (sync_humidity_range_row); a rebuilt sensor screen clears it.
    RangeRowView::Saved humidity_row_saved_;
    lv_obj_t *chart_full_arrow_ = nullptr;
    lv_obj_t *chart_full_host_ = nullptr;
    // Single-sensor value axis: only the open chart has one, so one set.
    lv_obj_t *value_axis_labels_[ChartValueAxis::kLabels] = {};
    lv_obj_t *graph_tag_dots_[ChartTags::kMaxTags] = {};
    // Each live chart's left and right edges before the axis moved it; a
    // chart's entry goes when the chart is deleted (on_chart_frame_deleted_cb).
    ChartFrameTable<ChartAxisView::Frame, 16> chart_frames_;
    // Two-line temperature chart: the outdoor line's own MAX/MIN/NOW tags.
    lv_obj_t *temp_out_label_min_ = nullptr;
    lv_obj_t *temp_out_label_now_ = nullptr;
    lv_obj_t *temp_out_label_max_ = nullptr;
    lv_obj_t *chart_period_title_ = nullptr;
    lv_obj_t *temp_graph_label_min_ = nullptr;
    lv_obj_t *temp_graph_label_now_ = nullptr;
    lv_obj_t *temp_graph_label_max_ = nullptr;
    lv_obj_t *temp_graph_zone_overlay_ = nullptr;
    lv_obj_t *temp_graph_zone_bands_[kMaxGraphZoneBands] = {};
    lv_obj_t *temp_graph_time_labels_[7] = {};
    lv_obj_t *rh_graph_label_min_ = nullptr;
    lv_obj_t *rh_graph_label_now_ = nullptr;
    lv_obj_t *rh_graph_label_max_ = nullptr;
    lv_obj_t *rh_graph_zone_overlay_ = nullptr;
    lv_obj_t *rh_graph_zone_bands_[kMaxGraphZoneBands] = {};
    lv_obj_t *rh_graph_time_labels_[7] = {};
    lv_obj_t *voc_graph_label_min_ = nullptr;
    lv_obj_t *voc_graph_label_now_ = nullptr;
    lv_obj_t *voc_graph_label_max_ = nullptr;
    lv_obj_t *voc_graph_zone_overlay_ = nullptr;
    lv_obj_t *voc_graph_zone_bands_[kMaxGraphZoneBands] = {};
    lv_obj_t *voc_graph_time_labels_[7] = {};
    lv_obj_t *nox_graph_label_min_ = nullptr;
    lv_obj_t *nox_graph_label_now_ = nullptr;
    lv_obj_t *nox_graph_label_max_ = nullptr;
    lv_obj_t *nox_graph_zone_overlay_ = nullptr;
    lv_obj_t *nox_graph_zone_bands_[kMaxGraphZoneBands] = {};
    lv_obj_t *nox_graph_time_labels_[7] = {};
    lv_obj_t *optional_gas_graph_label_min_ = nullptr;
    lv_obj_t *optional_gas_graph_label_now_ = nullptr;
    lv_obj_t *optional_gas_graph_label_max_ = nullptr;
    lv_obj_t *optional_gas_graph_zone_overlay_ = nullptr;
    lv_obj_t *optional_gas_graph_zone_bands_[kMaxGraphZoneBands] = {};
    lv_obj_t *optional_gas_graph_time_labels_[7] = {};
    lv_obj_t *hcho_graph_label_min_ = nullptr;
    lv_obj_t *hcho_graph_label_now_ = nullptr;
    lv_obj_t *hcho_graph_label_max_ = nullptr;
    lv_obj_t *hcho_graph_zone_overlay_ = nullptr;
    lv_obj_t *hcho_graph_zone_bands_[kMaxGraphZoneBands] = {};
    lv_obj_t *hcho_graph_time_labels_[7] = {};
    lv_obj_t *co2_graph_label_min_ = nullptr;
    lv_obj_t *co2_graph_label_now_ = nullptr;
    lv_obj_t *co2_graph_label_max_ = nullptr;
    lv_obj_t *co2_graph_zone_overlay_ = nullptr;
    lv_obj_t *co2_graph_zone_bands_[kMaxGraphZoneBands] = {};
    lv_obj_t *co2_graph_time_labels_[7] = {};
    lv_obj_t *co_graph_label_min_ = nullptr;
    lv_obj_t *co_graph_label_now_ = nullptr;
    lv_obj_t *co_graph_label_max_ = nullptr;
    lv_obj_t *co_graph_zone_overlay_ = nullptr;
    lv_obj_t *co_graph_zone_bands_[kMaxGraphZoneBands] = {};
    lv_obj_t *co_graph_time_labels_[7] = {};
    lv_obj_t *pm05_graph_label_min_ = nullptr;
    lv_obj_t *pm05_graph_label_now_ = nullptr;
    lv_obj_t *pm05_graph_label_max_ = nullptr;
    lv_obj_t *pm05_graph_zone_overlay_ = nullptr;
    lv_obj_t *pm05_graph_zone_bands_[kMaxGraphZoneBands] = {};
    lv_obj_t *pm05_graph_time_labels_[7] = {};
    lv_obj_t *pm25_4_graph_label_min_ = nullptr;
    lv_obj_t *pm25_4_graph_label_now_ = nullptr;
    lv_obj_t *pm25_4_graph_label_max_ = nullptr;
    lv_obj_t *pm25_4_graph_zone_overlay_ = nullptr;
    lv_obj_t *pm25_4_graph_zone_bands_[kMaxGraphZoneBands] = {};
    lv_obj_t *pm25_4_graph_time_labels_[7] = {};
    lv_obj_t *pm1_10_graph_label_min_ = nullptr;
    lv_obj_t *pm1_10_graph_label_now_ = nullptr;
    lv_obj_t *pm1_10_graph_label_max_ = nullptr;
    lv_obj_t *pm1_10_graph_zone_overlay_ = nullptr;
    lv_obj_t *pm1_10_graph_zone_bands_[kMaxGraphZoneBands] = {};
    lv_obj_t *pm1_10_graph_time_labels_[7] = {};
    lv_obj_t *pressure_graph_label_min_ = nullptr;
    lv_obj_t *pressure_graph_label_now_ = nullptr;
    lv_obj_t *pressure_graph_label_max_ = nullptr;
    lv_obj_t *pressure_graph_time_labels_[7] = {};
};
