// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

// The full-screen sensor chart (docs/CHARTS_HISTORY.md, "Full-screen chart"),
// behind the charts.fullscreen_enabled switch. ui/ChartFullScreen.h decides
// when the chart is full screen; ui/ChartFullScreenView.h moves its panel.

#include "ui/UiController.h"

#include "core/Logger.h"
#include "ui/ChartFullScreenView.h"
#include "ui/LvglRelease.h"
#include "ui/ui.h"

namespace {

constexpr const char *kTag = "ChartFull";

} // namespace

void UiController::on_chart_fullscreen_event_cb(lv_event_t *e) {
    if (instance_) instance_->on_chart_fullscreen_event(e);
}

bool UiController::chart_fullscreen_enabled() const {
    return storage.config().charts.fullscreen_enabled;
}

bool UiController::active_chart_panel(lv_obj_t *&panel, lv_obj_t *&chart) const {
    switch (info_sensor) {
        case INFO_TEMP: panel = objects.temperature_info_graph; chart = objects.chart_temp_info; break;
        case INFO_RH:
        case INFO_AH:
        case INFO_MR:
        case INFO_DP: panel = objects.rh_info_graph; chart = objects.chart_rh_info; break;
        case INFO_AQI: panel = objects.hcho_info_graph; chart = objects.chart_hcho_info; break;
        case INFO_VOC: panel = objects.voc_info_graph; chart = objects.chart_voc_info; break;
        case INFO_NOX: panel = objects.nox_info_graph; chart = objects.chart_nox_info; break;
        case INFO_OPTIONAL_GAS:
            panel = objects.optional_gas_info_graph;
            chart = objects.chart_optional_gas_info;
            break;
        case INFO_HCHO: panel = objects.hcho_info_graph; chart = objects.chart_hcho_info; break;
        case INFO_CO2: panel = objects.co2_info_graph; chart = objects.chart_co2_info; break;
        case INFO_PM05: panel = objects.pm05_info_graph; chart = objects.chart_pm05_info; break;
        case INFO_PM25:
        case INFO_PM4: panel = objects.pm25_4_graph; chart = objects.chart_pm25_4_graph; break;
        case INFO_PM1:
        case INFO_PM10: panel = objects.pm1_10_info_graph; chart = objects.chart_pm1_10_info; break;
        case INFO_CO: panel = objects.co_info_graph; chart = objects.chart_co_info; break;
        case INFO_PRESSURE_3H:
        case INFO_PRESSURE_24H: panel = objects.pressure_info_graph; chart = objects.chart_pressure_info; break;
        default: return false;
    }
    return panel && chart;
}

bool UiController::chart_fullscreen_chart_shown() const {
    const bool pressure = info_sensor == INFO_PRESSURE_3H || info_sensor == INFO_PRESSURE_24H;
    return info_chart_shown() && !(pressure && pressure_altitude_overlay_open_);
}

void UiController::sync_chart_fullscreen() {
    const bool enabled = chart_fullscreen_enabled();
    const bool shown = chart_fullscreen_chart_shown();
    const bool full = chart_full_.sync(enabled, shown, static_cast<int>(info_sensor));
    if (!full && chart_full_saved_.panel) {
        // Every hidden button gets back what it had when full screen started.
        ChartFullScreenView::leave(chart_full_host_, chart_full_saved_);
        // Then the ones with their own rules (range switches, chart/text,
        // altitude, period arrows and title, the sensor's name and value) are
        // set by those rules, as on any redraw; sync_info_graph_button_state
        // comes back here with nothing left to put back.
        sync_info_graph_button_state();
        sync_pressure_altitude_ui();
        sync_chart_period_header();
        // Redraw the chart, its labels and the header at their normal size.
        invalidate_active_graph_refresh_cache();
        data_dirty = true;
    }

    lv_obj_t *panel = nullptr;
    lv_obj_t *chart = nullptr;
    const bool has_panel = active_chart_panel(panel, chart);
    if (!ChartFullScreen::State::arrowShown(enabled, shown) || !has_panel) {
        if (chart_full_arrow_ && lv_obj_is_valid(chart_full_arrow_)) {
            lv_obj_add_flag(chart_full_arrow_, LV_OBJ_FLAG_HIDDEN);
        }
        return;
    }
    const lv_color_t icon = active_text_color();
    if (!chart_full_arrow_ || !lv_obj_is_valid(chart_full_arrow_)) {
        chart_full_arrow_ = ChartFullScreenView::createArrow(panel, chart, icon);
        lv_obj_add_event_cb(chart_full_arrow_, on_chart_fullscreen_event_cb, LV_EVENT_CLICKED, nullptr);
    }
    ChartFullScreenView::placeArrow(chart_full_arrow_, panel, chart, objects.btn_back_1, full, icon);

    if (full) {
        // Only the chart, the arrow and the top bar's dot, value, unit and
        // title (sensor, range and period, sync_chart_period_header): no
        // other button. The redraw's own rules show some buttons again, so
        // this runs after them every time, and the title is placed after the
        // buttons are hidden and the arrow is in the top bar.
        ChartFullScreenView::hideButtons(chart_full_saved_);
        sync_chart_period_header();
    }
}

void UiController::on_chart_fullscreen_event(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    const bool enabled = chart_fullscreen_enabled();
    const bool shown = chart_fullscreen_chart_shown();
    const bool full = chart_full_.tapArrow(enabled, shown, static_cast<int>(info_sensor));
    if (full && !chart_full_saved_.panel) {
        lv_obj_t *panel = nullptr;
        lv_obj_t *chart = nullptr;
        if (!active_chart_panel(panel, chart)) {
            LOGE(kTag, "no chart panel for sensor %d", static_cast<int>(info_sensor));
            chart_full_.leavePage();
        } else {
            if (!chart_full_host_ || !lv_obj_is_valid(chart_full_host_)) {
                chart_full_host_ =
                    ChartFullScreenView::createHost(objects.page_sensors_info, objects.container_settings_header_1);
            }
            lv_obj_t *const top_bar_buttons[ChartFullScreenView::kTopBarButtons] = {
                objects.btn_back_1, objects.btn_info_graph, objects.btn_chart_period_prev,
                objects.btn_chart_period_next, objects.btn_set_altitude};
            const ChartFullScreenView::Enter entered =
                ChartFullScreenView::enter(chart_full_host_, panel, chart, top_bar_buttons, chart_full_saved_);
            if (entered == ChartFullScreenView::Enter::LayoutDoesNotFit) {
                LOGE(kTag, "sensor %d's chart does not fit full screen (panel %d px high, area %d px)",
                     static_cast<int>(info_sensor), static_cast<int>(lv_obj_get_height(panel)),
                     static_cast<int>(lv_obj_get_height(chart_full_host_)));
                chart_full_.leavePage();
            } else if (entered == ChartFullScreenView::Enter::TooManyButtons) {
                LOGE(kTag, "sensor %d's page has more than %u buttons to hide in full screen",
                     static_cast<int>(info_sensor), static_cast<unsigned>(ChartFullScreen::HiddenButtons::kMax));
                chart_full_.leavePage();
            }
        }
    }
    // sync_chart_fullscreen (run by the redraw) puts the panel back when the
    // tap ended full screen.
    invalidate_active_graph_refresh_cache();
    update_sensor_info_ui();
}

void UiController::release_chart_fullscreen() {
    chart_full_.leavePage();
    if (chart_full_saved_.panel) {
        ChartFullScreenView::leave(chart_full_host_, chart_full_saved_);
    }
    release_lvgl_obj(chart_full_arrow_);
    release_lvgl_obj(chart_full_host_);
}
