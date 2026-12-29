// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

// The value axis and pinned MAX/MIN/NOW tags of the single-sensor charts
// (docs/CHARTS_HISTORY.md, "Value axis"): round value labels up the left of
// each chart, fitted by MultiChartAxis, and each tag next to its point. All of
// it sits behind charts.axis_enabled (off by default); off, apply_chart_axis
// draws the stock scale (ChartStockAxis) and the tags stay in their corners.

#include "ui/UiController.h"

#include "core/Logger.h"
#include "ui/LvglRelease.h"
#include "ui/ui.h"

namespace {

constexpr const char *kTag = "ChartAxis";

} // namespace

bool UiController::chart_frame(lv_obj_t *chart, ChartAxisView::Frame &out) {
    if (const ChartAxisView::Frame *known = chart_frames_.find(chart)) {
        out = *known;
        return true;
    }
    // First sight of this chart: its edges as the layout made them.
    lv_obj_update_layout(chart);
    ChartAxisView::Frame frame;
    frame.left = lv_obj_get_x(chart);
    frame.right = lv_obj_get_x(chart) + lv_obj_get_width(chart);
    if (!chart_frames_.add(chart, frame)) {
        LOGE(kTag, "no room to remember chart %u's edges (%u live charts)",
             static_cast<unsigned>(chart_frames_.size() + 1), static_cast<unsigned>(chart_frames_.size()));
        return false;
    }
    // The sensor screen is deleted when you leave it and built again with new
    // charts: forget this one's edges when it goes.
    lv_obj_add_event_cb(chart, on_chart_frame_deleted_cb, LV_EVENT_DELETE, nullptr);
    out = frame;
    return true;
}

void UiController::on_chart_frame_deleted_cb(lv_event_t *e) {
    if (instance_) instance_->chart_frames_.forget(lv_event_get_target(e));
}

// The chart's day band and message are its siblings, placed on the chart
// while its series is filled, before the value labels move its left edge:
// put them back on the chart as it now stands.
void UiController::follow_chart_frame(lv_obj_t *chart) {
    lv_obj_t *const container = lv_obj_get_parent(chart);
    lv_obj_update_layout(chart);
    if (chart_band_overlay_ && lv_obj_is_valid(chart_band_overlay_) &&
        lv_obj_get_parent(chart_band_overlay_) == container) {
        lv_obj_set_pos(chart_band_overlay_, lv_obj_get_x(chart), lv_obj_get_y(chart));
        lv_obj_set_size(chart_band_overlay_, lv_obj_get_width(chart), lv_obj_get_height(chart));
    }
    if (chart_message_label_ && lv_obj_is_valid(chart_message_label_) &&
        lv_obj_get_parent(chart_message_label_) == container &&
        !lv_obj_has_flag(chart_message_label_, LV_OBJ_FLAG_HIDDEN)) {
        lv_obj_align_to(chart_message_label_, chart, LV_ALIGN_CENTER, 0, 0);
    }
}

bool UiController::chart_axis_enabled() const {
    return storage.config().charts.axis_enabled;
}

void UiController::restore_chart_frame(lv_obj_t *chart) {
    const ChartAxisView::Frame *frame = chart_frames_.find(chart);
    if (!frame) return;
    lv_obj_set_x(chart, frame->left);
    lv_obj_set_width(chart, frame->right - frame->left);
    follow_chart_frame(chart);
}

void UiController::apply_stock_axis(lv_obj_t *chart,
                                    const ChartStockAxis::Range &stock,
                                    uint8_t vertical_divisions,
                                    GraphAxisRange &out) {
    // Switched off since the value scale was drawn: no labels, no dots, no
    // outdoor tags, and the chart back at its own edges.
    release_value_axis_objects();
    restore_chart_frame(chart);
    lv_chart_set_div_line_count(chart, stock.horizontal_divisions, vertical_divisions);
    lv_chart_set_range(chart, LV_CHART_AXIS_PRIMARY_Y, stock.y_min, stock.y_max);
    out.y_min_display = stock.y_min_display;
    out.y_max_display = stock.y_max_display;
    out.step = stock.step;
    out.y_min = stock.y_min;
    out.y_max = stock.y_max;
    out.horizontal_divisions = stock.horizontal_divisions;
}

bool UiController::apply_chart_axis(lv_obj_t *chart,
                                    float low,
                                    float high,
                                    const ChartValueAxis::Limits &limits,
                                    const char *unit,
                                    uint8_t vertical_divisions,
                                    const ChartStockAxis::Range &stock,
                                    GraphAxisRange &out) {
    if (!chart_axis_enabled()) {
        apply_stock_axis(chart, stock, vertical_divisions, out);
        return true;
    }
    return apply_value_axis(chart, low, high, limits, unit, vertical_divisions, out);
}

bool UiController::apply_value_axis(lv_obj_t *chart,
                                    float low,
                                    float high,
                                    const ChartValueAxis::Limits &limits,
                                    const char *unit,
                                    uint8_t vertical_divisions,
                                    GraphAxisRange &out) {
    ChartAxisView::Frame frame;
    if (!chart_frame(chart, frame)) return false;
    // Fitted to the values alone, so the line fills as much of the plot as it
    // can; the tags go wherever they fit (ChartAxisView::pinTags).
    ChartValueAxis::Range range;
    if (!ChartValueAxis::fit(low, high, limits, range)) {
        LOGE(kTag, "no value axis for %.3f..%.3f %s", static_cast<double>(low), static_cast<double>(high),
             unit ? unit : "");
        return false;
    }
    const lv_color_t border = lv_obj_get_style_border_color(chart, LV_PART_MAIN);
    // The time labels' muted colour (ensure_graph_time_labels).
    const lv_color_t muted = lv_color_mix(active_text_color(), border, LV_OPA_30);
    if (!ChartAxisView::placeValueAxis(chart, frame, range, unit, &ui_font_jet_reg_14, muted, value_axis_labels_)) {
        LOGE(kTag, "value labels for %.3f..%.3f %s do not fit", static_cast<double>(range.axis.min),
             static_cast<double>(range.axis.max()), unit ? unit : "");
        return false;
    }
    follow_chart_frame(chart);
    lv_chart_set_div_line_count(chart, ChartValueAxis::kLabels, vertical_divisions);
    lv_chart_set_range(chart, LV_CHART_AXIS_PRIMARY_Y, range.coord_min, range.coord_max);
    out.y_min_display = range.axis.min;
    out.y_max_display = range.axis.max();
    out.step = range.axis.step;
    out.y_min = range.coord_min;
    out.y_max = range.coord_max;
    out.horizontal_divisions = ChartValueAxis::kLabels;
    return true;
}

namespace {

void log_pin_result(ChartAxisView::PinResult result) {
    switch (result) {
        case ChartAxisView::PinResult::Pinned:
        case ChartAxisView::PinResult::NoValues:
            return;
        case ChartAxisView::PinResult::BadInput:
            LOGE(kTag, "chart tags not pinned: a chart, line or tag is missing");
            return;
        case ChartAxisView::PinResult::Shifted:
            LOGE(kTag, "chart tags not pinned: a line is drawn from a start point other than 0");
            return;
        case ChartAxisView::PinResult::NoRoom:
            LOGE(kTag, "chart tags hidden: no spot clear of the lines and the other tags");
            return;
    }
}

} // namespace

void UiController::pin_graph_tags(lv_obj_t *chart, lv_obj_t *label_min, lv_obj_t *label_now, lv_obj_t *label_max) {
    // Value scale off: the tags stay in the chart's corners
    // (ensure_graph_stat_overlays).
    if (!chart_axis_enabled()) return;
    ChartAxisView::Line line;
    line.series = lv_chart_get_series_next(chart, nullptr);
    line.tags[0] = label_max;
    line.tags[1] = label_min;
    line.tags[2] = label_now;
    line.dots = &graph_tag_dots_[0];
    line.dot_colour = line.series ? lv_chart_get_series_color(chart, line.series) : lv_color_black();
    // Dots of a two-line chart's second line, when another chart had one.
    for (size_t i = ChartAxisView::kTagsPerLine; i < ChartTags::kMaxTags; ++i) {
        if (graph_tag_dots_[i] && lv_obj_is_valid(graph_tag_dots_[i])) {
            lv_obj_add_flag(graph_tag_dots_[i], LV_OBJ_FLAG_HIDDEN);
        }
    }
    log_pin_result(ChartAxisView::pinTags(chart, &line, 1));
}

void UiController::pin_temperature_tags(bool outdoor) {
    if (!chart_axis_enabled()) return;
    lv_obj_t *chart = objects.chart_temp_info;
    if (!outdoor) {
        pin_graph_tags(chart, temp_graph_label_min_, temp_graph_label_now_, temp_graph_label_max_);
        return;
    }
    // Weather on (docs/WEATHER.md): both lines' tags, indoor first; pinTags
    // keeps them clear of the INDOOR and OUTDOOR legend chips.
    ChartAxisView::Line lines[2];
    lines[0].series = lv_chart_get_series_next(chart, nullptr);
    lines[1].series = lines[0].series ? lv_chart_get_series_next(chart, lines[0].series) : nullptr;
    lv_obj_t *const tags[2][ChartAxisView::kTagsPerLine] = {
        {temp_graph_label_max_, temp_graph_label_min_, temp_graph_label_now_},
        {temp_out_label_max_, temp_out_label_min_, temp_out_label_now_},
    };
    for (size_t l = 0; l < 2; ++l) {
        for (size_t k = 0; k < ChartAxisView::kTagsPerLine; ++k) lines[l].tags[k] = tags[l][k];
        lines[l].dots = &graph_tag_dots_[l * ChartAxisView::kTagsPerLine];
        lines[l].dot_colour =
            lines[l].series ? lv_chart_get_series_color(chart, lines[l].series) : lv_color_black();
    }
    log_pin_result(ChartAxisView::pinTags(chart, lines, 2));
}

void UiController::release_value_axis_objects() {
    release_lvgl_obj_array(value_axis_labels_, ChartValueAxis::kLabels);
    release_lvgl_obj_array(graph_tag_dots_, ChartTags::kMaxTags);
    release_lvgl_obj(temp_out_label_min_);
    release_lvgl_obj(temp_out_label_now_);
    release_lvgl_obj(temp_out_label_max_);
}
