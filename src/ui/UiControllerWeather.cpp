// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Outdoor temperature (docs/WEATHER.md). With weather on, the temperature card
// is split like the RH/AH card: indoor on top, outdoor below a divider. The
// outdoor half shows the latest result only — a value after a good check,
// otherwise the reason, never an older value. The temperature chart then also
// draws the outdoor line. With weather off, the card and chart are the
// owner's, unchanged.

#include "ui/UiController.h"

#include <cmath>
#include <stdio.h>
#include <time.h>

#include "ui/UiLocalization.h"
#include "modules/TimeManager.h"
#include "ui/UiText.h"
#include "ui/screens.h"

namespace {

const char *outdoor_message_text(UiOutdoorTemp::Message message) {
    switch (message) {
        case UiOutdoorTemp::Message::SetUp: return UiText::MsgWeatherSetUp();
        case UiOutdoorTemp::Message::NoInternet: return UiText::MsgWeatherNoInternet();
        case UiOutdoorTemp::Message::BadKey: return UiText::MsgWeatherBadKey();
        case UiOutdoorTemp::Message::Service: return UiText::MsgWeatherServiceError();
        case UiOutdoorTemp::Message::None: break;
    }
    return "";
}

}  // namespace

void UiController::update_temp_card_weather() {
    const WeatherManager::Snapshot snap = weatherManager.snapshot();
    const UiOutdoorTemp::State state = UiOutdoorTemp::resolve(snap.status);
    if (state.visible != temp_split_on_) {
        temp_split_on_ = state.visible;
        outdoor_drawn_ = false;
        // An open temperature chart adds or drops its outdoor line now.
        invalidate_active_graph_refresh_cache();
    }
    // The dot ages with the reading, so it is worked out on every call.
    const UiOutdoorTemp::Dot dot =
        UiOutdoorTemp::dot(snap.status, snap.dt, time(nullptr), timeManager.isSystemTimeTrusted());
    if (outdoor_drawn_ && snap.seq == outdoor_shown_.seq && snap.status == outdoor_shown_.status &&
        temp_units_c == outdoor_units_c_shown_ && dot == outdoor_dot_shown_) {
        return;
    }
    outdoor_shown_ = snap;
    outdoor_dot_shown_ = dot;
    outdoor_units_c_shown_ = temp_units_c;
    outdoor_state_ = state;
    outdoor_drawn_ = true;

    if (state.visible) {
        char buf[16];
        const char *value = UiText::ValueMissing();
        if (state.show_value && !state.waiting &&
            UiOutdoorTemp::formatTemperature(snap.temp_c, temp_units_c, buf, sizeof(buf))) {
            value = buf;
        }
        safe_label_set_text(objects.label_temp_out_value, value);
        safe_label_set_text_static(objects.label_temp_out_unit, temp_units_c ? UiText::UnitC() : UiText::UnitF());
        safe_label_set_text_static(objects.label_temp_out_message, outdoor_message_text(state.message));
        // Outdoors has no comfort range: the dot shows how good the reading is.
        set_dot_color(objects.dot_temp_out, outdoor_dot_color(dot));
    }
    sync_temp_card_visibility();
}

lv_color_t UiController::outdoor_dot_color(UiOutdoorTemp::Dot dot) {
    switch (dot) {
        case UiOutdoorTemp::Dot::Fresh: return color_green();
        case UiOutdoorTemp::Dot::Stale: return color_yellow();
        case UiOutdoorTemp::Dot::Failed: return color_red();
        case UiOutdoorTemp::Dot::Neutral: break;
    }
    return color_inactive();
}

void UiController::sync_temp_card_visibility() {
    const bool split = temp_split_on_;
    const bool dots = led_indicators_enabled;
    // Weather off: the owner's card.
    set_visible(objects.label_temp_title_1, !split);
    set_visible(objects.label_temp_value_1, !split);
    set_visible(objects.label_temp_unit_1, !split);
    set_visible(objects.dot_temp_1, !split && dots);
    // Weather on: indoor on top, outdoor below the divider.
    set_visible(objects.label_temp_in_title, split);
    set_visible(objects.label_temp_in_value, split);
    set_visible(objects.label_temp_in_unit, split);
    set_visible(objects.dot_temp_in, split && dots);
    set_visible(objects.line_temp_split, split);
    set_visible(objects.label_temp_out_title, split);
    set_visible(objects.dot_temp_out, split && dots);
    set_visible(objects.label_temp_out_value, split && outdoor_state_.show_value);
    set_visible(objects.label_temp_out_unit, split && outdoor_state_.show_value);
    set_visible(objects.label_temp_out_message, split && !outdoor_state_.show_value);
}

lv_chart_series_t *UiController::ensure_outdoor_temp_series(lv_obj_t *chart) {
    // The main line is the chart's first series (ensure_info_chart_series);
    // the outdoor line is the second, in the colour it has on the multi-sensor chart.
    lv_chart_series_t *main = lv_chart_get_series_next(chart, nullptr);
    if (!main) return nullptr;
    const lv_color_t colour = lv_color_hex(kOutdoorTempLineColour);
    lv_chart_series_t *series = lv_chart_get_series_next(chart, main);
    if (!series) {
        series = lv_chart_add_series(chart, colour, LV_CHART_AXIS_PRIMARY_Y);
        if (!series) return nullptr;
    }
    lv_chart_set_series_color(chart, series, colour);
    lv_chart_set_all_value(chart, series, LV_CHART_POINT_NONE);
    return series;
}

void UiController::remove_outdoor_temp_series(lv_obj_t *chart) {
    lv_chart_series_t *main = lv_chart_get_series_next(chart, nullptr);
    lv_chart_series_t *series = main ? lv_chart_get_series_next(chart, main) : nullptr;
    if (series) lv_chart_remove_series(chart, series);
}

void UiController::update_temp_chart_legend(bool shown) {
    lv_obj_t *chart = objects.chart_temp_info;
    if (!shown) {
        for (lv_obj_t *chip : {temp_chart_legend_, temp_chart_legend_out_}) {
            if (chip && lv_obj_is_valid(chip)) lv_obj_add_flag(chip, LV_OBJ_FLAG_HIDDEN);
        }
        return;
    }
    lv_chart_series_t *main = lv_chart_get_series_next(chart, nullptr);
    if (!main) return;
    // One chip per line, its border and name in the line's colour on the
    // chart's dark background, so the two lines are told apart at a glance.
    const lv_color_t chip_bg = solid_tag_bg(chart, lv_obj_get_style_bg_color(chart, LV_PART_MAIN));
    const struct {
        lv_obj_t *&chip;
        lv_color_t colour;
        const char *name;
    } chips[] = {{temp_chart_legend_out_, lv_color_hex(kOutdoorTempLineColour), UiText::LabelTempOutdoor()},
                 {temp_chart_legend_, lv_chart_get_series_color(chart, main), UiText::LabelTempIndoor()}};
    lv_obj_t *right = nullptr;
    for (const auto &c : chips) {
        ensure_graph_badge(chart, c.chip, LV_ALIGN_BOTTOM_RIGHT, -8, -6);
        lv_obj_set_style_text_font(c.chip, UiLocalization::bodyFont14(ui_language), LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_bg_color(c.chip, chip_bg, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_border_color(c.chip, c.colour, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_text_color(c.chip, c.colour, LV_PART_MAIN | LV_STATE_DEFAULT);
        safe_label_set_text(c.chip, c.name);
        if (right) {
            lv_obj_align_to(c.chip, right, LV_ALIGN_OUT_LEFT_MID, -6, 0);
        } else {
            lv_obj_align(c.chip, LV_ALIGN_BOTTOM_RIGHT, -8, -6);
        }
        lv_obj_clear_flag(c.chip, LV_OBJ_FLAG_HIDDEN);
        right = c.chip;
    }
}

void UiController::update_temp_outdoor_tags(const SensorGraphProfile &profile, const GraphSeriesStats *outdoor) {
    lv_obj_t *chart = objects.chart_temp_info;
    lv_obj_t **tags[] = {&temp_out_label_min_, &temp_out_label_now_, &temp_out_label_max_};
    if (!outdoor) {
        for (lv_obj_t **tag : tags) {
            if (*tag && lv_obj_is_valid(*tag)) lv_obj_add_flag(*tag, LV_OBJ_FLAG_HIDDEN);
        }
        return;
    }
    // The outdoor line's own MIN/NOW/MAX, pinned to its points like the
    // indoor ones (pin_temperature_tags): its colour on the chart's dark
    // background, so each tag is told apart from the indoor line's.
    const lv_color_t colour = lv_color_hex(kOutdoorTempLineColour);
    const lv_color_t chip_bg = solid_tag_bg(chart, lv_obj_get_style_bg_color(chart, LV_PART_MAIN));
    const struct {
        lv_obj_t *&tag;
        const char *label;
        float value;
    } outs[] = {
        {temp_out_label_min_, profile.label_min ? profile.label_min : "MIN", outdoor->min_value},
        {temp_out_label_now_, profile.label_now ? profile.label_now : "NOW", outdoor->latest_value},
        {temp_out_label_max_, profile.label_max ? profile.label_max : "MAX", outdoor->max_value},
    };
    for (const auto &o : outs) {
        ensure_graph_badge(chart, o.tag, LV_ALIGN_TOP_LEFT, 0, 0);
        lv_obj_set_style_bg_color(o.tag, chip_bg, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_border_color(o.tag, colour, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_text_color(o.tag, colour, LV_PART_MAIN | LV_STATE_DEFAULT);
        char text[32];
        if (outdoor->has_values && std::isfinite(o.value)) {
            snprintf(text, sizeof(text), "%s %.1f%s", o.label, static_cast<double>(o.value), profile.unit ? profile.unit : "");
        } else {
            snprintf(text, sizeof(text), "%s --", o.label);
        }
        safe_label_set_text(o.tag, text);
        lv_obj_clear_flag(o.tag, LV_OBJ_FLAG_HIDDEN);
    }
}
