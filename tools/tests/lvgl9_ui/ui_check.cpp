// SPDX-FileCopyrightText: 2026 Volodymyr Papush (21CNCStudio)
// SPDX-License-Identifier: GPL-3.0-or-later
#include <lvgl.h>
#include "ui/screens.h"
#include "ui/ChartBand.h"
#include "ui/ChartFullScreenView.h"
#include "ui/ChartHeaderTitle.h"
#include "ui/ChartHeaderView.h"
#include "ui/ChartPlot.h"
#include "ui/ChartValueAxis.h"
#include "ui/LongChartSeries.h"
#include "ui/RangeRow.h"
#include "ui/RangeRowView.h"
#include "ui/MultiChartAxis.h"
#include "ui/MultiChartPalette.h"
#include "ui/ThemeColorStorage.h"
#include "ui/UiCo2CardPresentation.h"
#include "ui/UiOutdoorTemp.h"
#include "ui/fonts.h"
#include "ui/VersionLabelLayout.h"
#include "core/AppVersion.h"
#include "src/widgets/chart/lv_chart_private.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

static int flushed = 0;
static uint16_t *presented = nullptr;
static void flush(lv_display_t *display, const lv_area_t *, uint8_t *pixels) {
    if (lv_display_flush_is_last(display)) {
        presented = reinterpret_cast<uint16_t *>(pixels);
        ++flushed;
    }
    lv_display_flush_ready(display);
}
static void log_message(lv_log_level_t level, const char *message) {
    std::fputs(message, stderr);
    if (level >= LV_LOG_LEVEL_ERROR) std::abort();
}

// ---- The weather-on temperature card (docs/WEATHER.md) ----------------------

// The UI texts, read from the same tables as the firmware (ui/UiStrings.cpp
// itself needs Arduino): one array per language, indexed by key.
enum Key {
#define UI_STR_ID(name) K_##name,
#include "ui/strings/UiStrings.keys.inc"
#undef UI_STR_ID
    K_COUNT
};
static const char *const kEn[] = {
#include "ui/strings/UiStrings.en.inc"
};
static const char *const kDe[] = {
#include "ui/strings/UiStrings.de.inc"
};
static const char *const kEs[] = {
#include "ui/strings/UiStrings.es.inc"
};
static const char *const kFr[] = {
#include "ui/strings/UiStrings.fr.inc"
};
static const char *const kIt[] = {
#include "ui/strings/UiStrings.it.inc"
};
static const char *const kPtBr[] = {
#include "ui/strings/UiStrings.ptbr.inc"
};
static const char *const kNl[] = {
#include "ui/strings/UiStrings.nl.inc"
};
static const char *const kZh[] = {
#include "ui/strings/UiStrings.zh.inc"
};
static const char *const kJa[] = {
#include "ui/strings/UiStrings.ja.inc"
};
static const char *const kPl[] = {
#include "ui/strings/UiStrings.pl.inc"
};
static const char *const kFi[] = {
#include "ui/strings/UiStrings.fi.inc"
};
struct Language {
    const char *name;
    const char *const *texts;
    size_t count;
    const lv_font_t *font14;  // as UiLocalization::bodyFont14
};
#define LANGUAGE(name, table, font) {name, table, sizeof(table) / sizeof(*table), font}
static const Language kLanguages[] = {
    LANGUAGE("en", kEn, &ui_font_jet_reg_14), LANGUAGE("de", kDe, &ui_font_jet_reg_14),
    LANGUAGE("es", kEs, &ui_font_jet_reg_14), LANGUAGE("fr", kFr, &ui_font_jet_reg_14),
    LANGUAGE("it", kIt, &ui_font_jet_reg_14), LANGUAGE("ptbr", kPtBr, &ui_font_jet_reg_14),
    LANGUAGE("nl", kNl, &ui_font_jet_reg_14), LANGUAGE("zh", kZh, &ui_font_noto_sans_sc_reg_14),
    LANGUAGE("ja", kJa, &ui_font_noto_sans_jp_reg_14), LANGUAGE("pl", kPl, &ui_font_jet_reg_14),
    LANGUAGE("fi", kFi, &ui_font_jet_reg_14),
};

static void fail(const char *what, const char *text) {
    std::fprintf(stderr, "%s: \"%s\"\n", what, text);
    std::abort();
}

static int text_lines(lv_obj_t *label) {
    lv_obj_update_layout(label);
    const lv_font_t *font = lv_obj_get_style_text_font(label, LV_PART_MAIN);
    const int line = lv_font_get_line_height(font);
    return (lv_obj_get_content_height(label) + line - 1) / line;
}

// Every visible child lies inside the card once laid out.
static void check_inside_card(lv_obj_t *card) {
    lv_obj_update_layout(card);
    lv_area_t c;
    lv_obj_get_coords(card, &c);
    for (uint32_t i = 0; i < lv_obj_get_child_count(card); ++i) {
        lv_obj_t *child = lv_obj_get_child(card, static_cast<int32_t>(i));
        if (lv_obj_has_flag(child, LV_OBJ_FLAG_HIDDEN)) continue;
        lv_area_t a;
        lv_obj_get_coords(child, &a);
        if (a.x1 < c.x1 || a.y1 < c.y1 || a.x2 > c.x2 || a.y2 > c.y2) {
            std::fprintf(stderr, "child %u (%d,%d)-(%d,%d) is outside the card (%d,%d)-(%d,%d)\n",
                         static_cast<unsigned>(i), static_cast<int>(a.x1), static_cast<int>(a.y1),
                         static_cast<int>(a.x2), static_cast<int>(a.y2), static_cast<int>(c.x1),
                         static_cast<int>(c.y1), static_cast<int>(c.x2), static_cast<int>(c.y2));
            std::abort();
        }
    }
}

static bool below(lv_obj_t *upper, lv_obj_t *lower) {
    lv_area_t u, l;
    lv_obj_get_coords(upper, &u);
    lv_obj_get_coords(lower, &l);
    return u.y2 < l.y1;
}

static bool left_of(lv_obj_t *left, lv_obj_t *right) {
    lv_area_t a, b;
    lv_obj_get_coords(left, &a);
    lv_obj_get_coords(right, &b);
    return a.x2 < b.x1;
}

static void show(lv_obj_t *obj, bool shown) {
    if (shown) lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
}

// The card as UiController::sync_temp_card_visibility leaves it for one
// weather result, with the LED dots on.
static void show_split(const UiOutdoorTemp::State &state) {
    for (lv_obj_t *obj : {objects.label_temp_title_1, objects.label_temp_value_1, objects.label_temp_unit_1,
                          objects.dot_temp_1})
        show(obj, !state.visible);
    for (lv_obj_t *obj : {objects.label_temp_in_title, objects.label_temp_in_value, objects.label_temp_in_unit,
                          objects.dot_temp_in, objects.line_temp_split, objects.label_temp_out_title,
                          objects.dot_temp_out})
        show(obj, state.visible);
    show(objects.label_temp_out_value, state.visible && state.show_value);
    show(objects.label_temp_out_unit, state.visible && state.show_value);
    show(objects.label_temp_out_message, state.visible && !state.show_value);
}

static void set_split_font(const lv_font_t *font14) {
    for (lv_obj_t *obj : {objects.label_temp_in_title, objects.label_temp_out_title, objects.label_temp_out_message})
        lv_obj_set_style_text_font(obj, font14, LV_PART_MAIN);
}

// Every language: both captions on one line, left of their dot; every reason
// on at most two lines inside the outdoor half; widest values on one line.
static void check_split_card_texts() {
    const UiOutdoorTemp::State failed = UiOutdoorTemp::resolve(WeatherApi::Status::ServiceError);
    const Key messages[] = {K_MsgWeatherSetUp, K_MsgWeatherNoInternet, K_MsgWeatherBadKey, K_MsgWeatherServiceError};
    for (const Language &language : kLanguages) {
        if (language.count != K_COUNT) fail("text table size differs from the keys", language.name);
        set_split_font(language.font14);
        show_split(failed);
        lv_label_set_text(objects.label_temp_in_title, language.texts[K_LabelTempIndoor]);
        lv_label_set_text(objects.label_temp_out_title, language.texts[K_LabelTempOutdoor]);
        for (lv_obj_t *title : {objects.label_temp_in_title, objects.label_temp_out_title}) {
            if (text_lines(title) != 1) fail("caption wraps", lv_label_get_text(title));
        }
        if (!left_of(objects.label_temp_in_title, objects.dot_temp_in))
            fail("indoor caption runs into its dot", language.texts[K_LabelTempIndoor]);
        if (!left_of(objects.label_temp_out_title, objects.dot_temp_out))
            fail("outdoor caption runs into its dot", language.texts[K_LabelTempOutdoor]);
        for (Key key : messages) {
            const char *text = language.texts[key];
            lv_label_set_text(objects.label_temp_out_message, text);
            if (text_lines(objects.label_temp_out_message) > 2) fail("weather reason needs three lines", text);
            if (!below(objects.label_temp_out_title, objects.label_temp_out_message))
                fail("weather reason overlaps the caption", text);
            if (!below(objects.line_temp_split, objects.label_temp_out_title)) fail("caption above the divider", text);
            check_inside_card(objects.card_temp_pro);
        }
    }
    set_split_font(&ui_font_jet_reg_14);
    show_split(UiOutdoorTemp::resolve(WeatherApi::Status::Ok));
    // The widest values: five characters in °C and in °F.
    for (const char *value : {"-12.5", "100.4", "-40.0"}) {
        for (lv_obj_t *label : {objects.label_temp_in_value, objects.label_temp_out_value}) {
            lv_label_set_text(label, value);
            if (text_lines(label) != 1) fail("value wraps", value);
        }
        if (!left_of(objects.label_temp_out_value, objects.label_temp_out_unit)) fail("value runs into its unit", value);
        check_inside_card(objects.card_temp_pro);
    }
    lv_label_set_text(objects.label_temp_in_unit, "\xC2\xB0" "F");
    lv_label_set_text(objects.label_temp_out_unit, "\xC2\xB0" "F");
    check_inside_card(objects.card_temp_pro);
    lv_label_set_text(objects.label_temp_in_unit, "\xC2\xB0" "C");
    lv_label_set_text(objects.label_temp_out_unit, "\xC2\xB0" "C");
    if (!below(objects.label_temp_in_value, objects.line_temp_split)) fail("indoor value crosses the divider", "");
}

// UiController::set_dot_color: the inactive grey has no glow.
static void set_dot_color(lv_obj_t *obj, lv_color_t color) {
    lv_obj_set_style_bg_color(obj, color, LV_PART_MAIN);
    lv_obj_set_style_border_color(obj, color, LV_PART_MAIN);
    lv_obj_set_style_shadow_color(obj, color, LV_PART_MAIN);
    lv_obj_set_style_shadow_opa(obj, lv_color_eq(color, lv_color_hex(0x3a3a3a)) ? LV_OPA_TRANSP : LV_OPA_COVER,
                                LV_PART_MAIN);
}

static void set_split(const char *indoor, const char *outdoor, WeatherApi::Status status, const char *reason) {
    const UiOutdoorTemp::State state = UiOutdoorTemp::resolve(status);
    show_split(state);
    lv_label_set_text(objects.label_temp_in_title, kEn[K_LabelTempIndoor]);
    lv_label_set_text(objects.label_temp_out_title, kEn[K_LabelTempOutdoor]);
    lv_label_set_text(objects.label_temp_in_value, indoor);
    lv_label_set_text(objects.label_temp_out_value, outdoor);
    lv_label_set_text(objects.label_temp_out_message, reason);
    // Indoor dot as a comfortable reading (color_green); the outdoor dot as
    // UiController::outdoor_dot_color, for a reading measured ten minutes ago.
    set_dot_color(objects.dot_temp_in, lv_color_hex(0x00c853));
    const time_t now = 1'800'000'000;
    uint32_t outdoor_dot = 0x3a3a3a;  // color_inactive
    switch (UiOutdoorTemp::dot(status, now - 10 * 60, now, true)) {
        case UiOutdoorTemp::Dot::Fresh: outdoor_dot = 0x00c853; break;   // color_green
        case UiOutdoorTemp::Dot::Stale: outdoor_dot = 0xffeb3b; break;   // color_yellow
        case UiOutdoorTemp::Dot::Failed: outdoor_dot = 0xff1100; break;  // color_red
        case UiOutdoorTemp::Dot::Neutral: break;
    }
    set_dot_color(objects.dot_temp_out, lv_color_hex(outdoor_dot));
    check_inside_card(objects.card_temp_pro);
}

// ---- The temperature chart with the outdoor line -----------------------------
// A stand-in for UiController's chart drawing (which needs the whole firmware):
// the same theme formula, the same ChartPlot/ChartBand helpers, synthetic data.

struct BandLine {
    std::vector<ChartBand::Point> points;
    lv_color_t colour{};
    int64_t pos_first = 0;
    int64_t pos_last = 0;
};
static BandLine g_bands[2];
static lv_obj_t *g_band_chart = nullptr;

struct BandFill {
    lv_layer_t *layer;
    lv_draw_fill_dsc_t fill;
    ChartBand::Frame frame;
};
static void fill_band(const ChartBand::Rect &rect, void *context) {
    BandFill &draw = *static_cast<BandFill *>(context);
    // A long chart's band can reach past its scale (ChartPlot::BandScale::LineOnly):
    // what is drawn must stay inside the plot.
    if (rect.y1 < draw.frame.y0 || rect.y2 > draw.frame.y0 + draw.frame.height || rect.x1 < draw.frame.x0 ||
        rect.x2 > draw.frame.x0 + draw.frame.width)
        fail("band drawn outside the plot", "band");
    const lv_area_t area = {rect.x1, rect.y1, rect.x2, rect.y2};
    lv_draw_fill(draw.layer, &draw.fill, &area);
}
static void draw_bands(lv_event_t *e) {
    lv_obj_t *chart = g_band_chart;
    const lv_chart_t *data = reinterpret_cast<const lv_chart_t *>(chart);
    const int32_t border = lv_obj_get_style_border_width(chart, LV_PART_MAIN);
    lv_area_t coords;
    lv_obj_get_coords(chart, &coords);
    ChartBand::Frame frame;
    frame.x0 = coords.x1 + lv_obj_get_style_pad_left(chart, LV_PART_MAIN) + border;
    frame.y0 = coords.y1 + lv_obj_get_style_pad_top(chart, LV_PART_MAIN) + border;
    frame.width = lv_obj_get_content_width(chart);
    frame.height = lv_obj_get_content_height(chart);
    frame.value_min = data->ymin[LV_CHART_AXIS_PRIMARY_Y];
    frame.value_max = data->ymax[LV_CHART_AXIS_PRIMARY_Y];
    for (size_t i = 2; i-- > 0;) {
        if (g_bands[i].points.empty()) continue;
        frame.pos_first = g_bands[i].pos_first;
        frame.pos_last = g_bands[i].pos_last;
        BandFill draw{lv_event_get_layer(e), {}, frame};
        lv_draw_fill_dsc_init(&draw.fill);
        draw.fill.color = g_bands[i].colour;
        draw.fill.opa = LV_OPA_40;  // kChartBandOpa
        const ChartBand::Result result =
            ChartBand::forEachRect(g_bands[i].points.data(), g_bands[i].points.size(), frame, &fill_band, &draw);
        if (result != ChartBand::Result::Drawn) fail("band not drawn", i == 0 ? "indoor" : "outdoor");
    }
}

static constexpr uint32_t kOutdoorTempLineColour = MultiChartPalette::kOutdoorTemperature;  // UiController::kOutdoorTempLineColour

// A day-shaped temperature: `mean` +- `swing`, coldest before dawn, drifting
// with the weather over the week.
static ChartPlot::Sample day_sample(double hours, float mean, float swing, float spread) {
    ChartPlot::Sample s;
    s.valid = s.has_range = true;
    s.mean = mean + swing * static_cast<float>(std::sin((hours - 9.0) / 24.0 * 2.0 * M_PI)) +
             swing * static_cast<float>(std::sin(hours / 168.0 * 2.0 * M_PI));
    s.low = s.mean - spread;
    s.high = s.mean + spread;
    return s;
}

static lv_obj_t *add_badge(lv_obj_t *chart, lv_align_t align, int x, int y, const char *text, lv_color_t bg,
                           lv_color_t border, lv_color_t colour) {
    lv_obj_t *label = lv_label_create(chart);
    lv_obj_set_style_text_font(label, &ui_font_jet_reg_14, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(label, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(label, 3, LV_PART_MAIN);
    lv_obj_set_style_radius(label, 8, LV_PART_MAIN);
    lv_obj_set_style_border_width(label, 1, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(label, LV_OPA_70, LV_PART_MAIN);
    lv_obj_set_style_bg_color(label, bg, LV_PART_MAIN);
    lv_obj_set_style_border_color(label, border, LV_PART_MAIN);
    lv_obj_set_style_text_color(label, colour, LV_PART_MAIN);
    lv_label_set_recolor(label, true);
    lv_label_set_text(label, text);
    lv_obj_align(label, align, x, y);
    return label;
}

// A band slot of `step` hours from `start`: a five-minute slot is one
// reading; a longer slot (Month: one local day) spans the lowest to the
// highest of its hourly readings, as a daily summary does.
static ChartPlot::Sample band_sample(double start, double step, float mean, float swing, float spread) {
    if (step <= 1.0) return day_sample(start + 0.5 * step, mean, swing, spread);
    ChartPlot::Sample s = day_sample(start + 0.5, mean, swing, spread);
    double sum = 0.0;
    size_t count = 0;
    for (double h = start + 0.5; h < start + step; h += 1.0, ++count) {
        const ChartPlot::Sample hour = day_sample(h, mean, swing, spread);
        sum += hour.mean;
        if (hour.low < s.low) s.low = hour.low;
        if (hour.high > s.high) s.high = hour.high;
    }
    s.mean = static_cast<float>(sum / static_cast<double>(count));
    return s;
}

// `line_count` line points every `line_step` hours; `band_count` band points
// every `band_step` hours (the 24h view: both five-minute; Month: 3 h and one day).
static void draw_temp_chart(size_t line_count, double line_step, size_t band_count, double band_step,
                            lv_obj_t *range_button) {
    for (lv_obj_t *child = lv_obj_get_child(lv_obj_get_parent(objects.temperature_info), 0); child;
         child = lv_obj_get_sibling(child, 1)) {
        if (child == objects.temperature_info || child == objects.container_settings_header_1 ||
            child == objects.sensors_info_bg)
            continue;
        lv_obj_add_flag(child, LV_OBJ_FLAG_HIDDEN);
    }
    show(objects.temperature_info, true);
    for (uint32_t i = 0; i < lv_obj_get_child_count(objects.temperature_info); ++i)
        show(lv_obj_get_child(objects.temperature_info, static_cast<int32_t>(i)), false);
    show(objects.temperature_info_graph, true);
    // The range row as with Month/Year/Lifetime on; the chosen range checked.
    for (lv_obj_t *button : {objects.btn_temp_range_1h, objects.btn_temp_range_3h, objects.btn_temp_range_24h,
                             objects.btn_temp_range_month, objects.btn_temp_range_year, objects.btn_temp_range_all}) {
        show(button, true);
        if (button == range_button) lv_obj_add_state(button, LV_STATE_CHECKED);
        else lv_obj_remove_state(button, LV_STATE_CHECKED);
    }
    lv_obj_t *chart = objects.chart_temp_info;
    lv_obj_clean(chart);
    while (lv_chart_series_t *s = lv_chart_get_series_next(chart, nullptr)) lv_chart_remove_series(chart, s);

    // UiController::apply_standard_info_chart_theme.
    const lv_color_t card_bg = lv_obj_get_style_bg_color(objects.card_co2_pro, LV_PART_MAIN);
    const lv_color_t border = lv_obj_get_style_border_color(objects.card_co2_pro, LV_PART_MAIN);
    const lv_color_t text = lv_obj_get_style_text_color(objects.label_temp_value_1, LV_PART_MAIN);
    const lv_color_t main_colour = lv_color_mix(border, text, LV_OPA_40);
    lv_chart_set_type(chart, LV_CHART_TYPE_LINE);
    lv_obj_set_style_bg_color(chart, card_bg, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(chart, LV_OPA_30, LV_PART_MAIN);
    lv_obj_set_style_border_color(chart, border, LV_PART_MAIN);
    lv_obj_set_style_border_width(chart, 1, LV_PART_MAIN);
    lv_obj_set_style_radius(chart, 12, LV_PART_MAIN);
    lv_obj_set_style_line_color(chart, lv_color_mix(border, card_bg, LV_OPA_50), LV_PART_MAIN);
    lv_obj_set_style_line_opa(chart, LV_OPA_50, LV_PART_MAIN);
    lv_obj_set_style_line_width(chart, 1, LV_PART_MAIN);
    lv_obj_set_style_line_width(chart, 3, LV_PART_ITEMS);
    lv_obj_set_style_line_opa(chart, LV_OPA_COVER, LV_PART_ITEMS);
    lv_obj_set_style_size(chart, 0, 0, LV_PART_INDICATOR);
    lv_chart_set_point_count(chart, static_cast<uint32_t>(line_count));

    ChartPlot::Options options;
    options.point_scale = 10.0f;
    ChartPlot::Span span;
    ChartPlot::Stats indoor_stats;
    ChartPlot::Stats outdoor_stats;
    const struct {
        float mean, swing, spread;
        lv_color_t colour;
    } lines[2] = {{21.5f, 0.8f, 0.6f, main_colour}, {2.0f, 6.0f, 1.5f, lv_color_hex(kOutdoorTempLineColour)}};
    for (size_t l = 0; l < 2; ++l) {
        std::vector<ChartPlot::Sample> line(line_count), band(band_count);
        for (size_t i = 0; i < line_count; ++i)
            line[i] = day_sample((i + 0.5) * line_step, lines[l].mean, lines[l].swing, lines[l].spread);
        for (size_t i = 0; i < band_count; ++i)
            band[i] = band_sample(i * band_step, band_step, lines[l].mean, lines[l].swing, lines[l].spread);
        std::vector<int32_t> values(line_count);
        ChartPlot::Stats stats = ChartPlot::plotLine(line.data(), line_count, options, values.data());
        const int64_t step_s = static_cast<int64_t>(band_step * 3600.0);
        const int64_t first = static_cast<int64_t>(0.5 * line_step * 3600.0);
        g_bands[l].points.resize(band_count);
        // 1h/3h/24h widen the scale for the band; Month leaves it to the line.
        const ChartPlot::BandScale band_scale =
            band_step <= 1.0 ? ChartPlot::BandScale::Widens : ChartPlot::BandScale::LineOnly;
        ChartPlot::plotBand(band.data(), band_count, static_cast<int64_t>(0.5 * band_step * 3600.0), step_s, options,
                            band_scale, g_bands[l].points.data(), stats);
        g_bands[l].colour = lines[l].colour;
        g_bands[l].pos_first = first;
        g_bands[l].pos_last = first + static_cast<int64_t>((line_count - 1) * line_step * 3600.0);
        lv_chart_series_t *series = lv_chart_add_series(chart, lines[l].colour, LV_CHART_AXIS_PRIMARY_Y);
        for (size_t i = 0; i < line_count; ++i)
            lv_chart_set_value_by_id(chart, series, static_cast<uint32_t>(i), values[i]);
        ChartPlot::widenSpan(span, stats.has_values, stats.scale_min, stats.scale_max);
        if (l == 0) indoor_stats = stats;
        else outdoor_stats = stats;
    }
    const float step = 5.0f;
    const float y_min = std::floor((span.min - step * 0.9f) / step) * step;
    const float y_max = std::ceil((span.max + step * 0.9f) / step) * step;
    lv_chart_set_range(chart, LV_CHART_AXIS_PRIMARY_Y, static_cast<int32_t>(y_min * 10),
                       static_cast<int32_t>(y_max * 10));
    lv_chart_set_div_line_count(chart, static_cast<uint8_t>(std::lround((y_max - y_min) / step)), 15);

    lv_obj_t *container = lv_obj_get_parent(chart);
    lv_obj_t *overlay = lv_obj_create(container);
    lv_obj_remove_style_all(overlay);
    lv_obj_update_layout(chart);
    lv_obj_set_pos(overlay, lv_obj_get_x(chart), lv_obj_get_y(chart));
    lv_obj_set_size(overlay, lv_obj_get_width(chart), lv_obj_get_height(chart));
    lv_obj_move_to_index(overlay, lv_obj_get_index(chart));
    g_band_chart = chart;
    lv_obj_add_event_cb(overlay, &draw_bands, LV_EVENT_DRAW_MAIN, nullptr);

    // UiController::set_temp_stat_chips: each chip shows both lines, each
    // value in its line's colour, on the chart's dark background.
    std::vector<ChartPlot::Stats> all = {indoor_stats, outdoor_stats};
    const lv_color_t colours[2] = {main_colour, lv_color_hex(kOutdoorTempLineColour)};
    const struct {
        const char *label;
        lv_align_t align;
        int x, y;
        float (*pick)(const ChartPlot::Stats &);
    } chips[] = {
        {"MIN", LV_ALIGN_BOTTOM_LEFT, 8, -6, [](const ChartPlot::Stats &st) { return st.min_value; }},
        {"NOW", LV_ALIGN_TOP_LEFT, 8, 6, [](const ChartPlot::Stats &st) { return st.latest_value; }},
        {"MAX", LV_ALIGN_TOP_RIGHT, -8, 6, [](const ChartPlot::Stats &st) { return st.max_value; }},
    };
    char buf[128];
    for (const auto &c : chips) {
        std::snprintf(buf, sizeof(buf), "%s #%06lx %.1f\xC2\xB0" "C#  #%06lx %.1f\xC2\xB0" "C#", c.label,
                      static_cast<unsigned long>(lv_color_to_u32(colours[0]) & 0xFFFFFFU), c.pick(all[0]),
                      static_cast<unsigned long>(lv_color_to_u32(colours[1]) & 0xFFFFFFU), c.pick(all[1]));
        add_badge(chart, c.align, c.x, c.y, buf, card_bg, border, text);
    }
    // UiController::update_temp_chart_legend: one chip per line in its colour.
    lv_obj_t *outdoor_chip = add_badge(chart, LV_ALIGN_BOTTOM_RIGHT, -8, -6, kEn[K_LabelTempOutdoor], card_bg,
                                       colours[1], colours[1]);
    lv_obj_t *indoor_chip = add_badge(chart, LV_ALIGN_BOTTOM_RIGHT, -8, -6, kEn[K_LabelTempIndoor], card_bg,
                                      colours[0], colours[0]);
    lv_obj_update_layout(chart);
    lv_obj_align_to(indoor_chip, outdoor_chip, LV_ALIGN_OUT_LEFT_MID, -6, 0);
}


// ---- Full-screen chart (docs/CHARTS_HISTORY.md, "Full-screen chart") ---------
// The arrow and the full-screen move are the firmware's own code
// (ui/ChartFullScreenView.cpp); the chart contents are drawn as above.

static lv_obj_t *g_full_host = nullptr;
static lv_obj_t *g_full_arrow = nullptr;
static ChartFullScreenView::Saved g_full_saved;

static lv_color_t full_icon_colour() { return lv_obj_get_style_text_color(objects.label_temp_value_1, LV_PART_MAIN); }

static bool overlaps(lv_obj_t *a, lv_obj_t *b) {
    lv_area_t first, second;
    lv_obj_get_coords(a, &first);
    lv_obj_get_coords(b, &second);
    return first.x1 <= second.x2 && second.x1 <= first.x2 && first.y1 <= second.y2 && second.y1 <= first.y2;
}

// On the normal page the arrow sits on the range row, right of the last range
// button, its right edge on the chart's. In full screen every button on the
// page is hidden but the arrow, which sits in the top bar at the back
// button's right end; the chart grows under the top bar, inside the screen.
static void check_full_layout(lv_obj_t *panel, lv_obj_t *chart, lv_obj_t *last_range, bool full) {
    lv_obj_update_layout(lv_screen_active());
    lv_obj_update_layout(panel);
    lv_area_t arrow, chart_area, last, header, back;
    lv_obj_get_coords(g_full_arrow, &arrow);
    lv_obj_get_coords(chart, &chart_area);
    lv_obj_get_coords(last_range, &last);
    lv_obj_get_coords(objects.container_settings_header_1, &header);
    lv_obj_get_coords(objects.btn_back_1, &back);
    if (overlaps(g_full_arrow, chart)) fail("full-screen arrow", "covers the chart");
    if (!full) {
        if (arrow.x2 != chart_area.x2) fail("full-screen arrow", "right edge is not the chart's right edge");
        if (arrow.x1 <= last.x2) fail("full-screen arrow", "overlaps the last range button");
        if (arrow.y1 != last.y1 || arrow.y2 != last.y2) fail("full-screen arrow", "not level with the range buttons");
        for (lv_obj_t *button : {objects.btn_back_1, objects.btn_info_graph, last_range})
            if (lv_obj_has_flag(button, LV_OBJ_FLAG_HIDDEN)) fail("full-screen chart", "a button stayed hidden after leaving");
        return;
    }
    if (lv_obj_get_parent(g_full_arrow) != objects.container_settings_header_1)
        fail("full-screen arrow", "not in the top bar");
    if (arrow.x2 != back.x2 || arrow.y1 != back.y1 || arrow.y2 != back.y2)
        fail("full-screen arrow", "not at the back button's right end");
    for (lv_obj_t *button : {objects.btn_back_1, objects.btn_info_graph, objects.btn_chart_period_prev,
                             objects.btn_chart_period_next, objects.btn_set_altitude})
        if (!lv_obj_has_flag(button, LV_OBJ_FLAG_HIDDEN)) fail("full-screen chart", "a top-bar button is showing");
    for (uint32_t i = 0; i < lv_obj_get_child_count(panel); ++i) {
        lv_obj_t *child = lv_obj_get_child(panel, static_cast<int32_t>(i));
        if (lv_obj_has_flag(child, LV_OBJ_FLAG_CHECKABLE) && !lv_obj_has_flag(child, LV_OBJ_FLAG_HIDDEN))
            fail("full-screen chart", "a range button is showing");
    }
    if (chart_area.y1 <= header.y2) fail("full-screen chart", "reaches into the top bar");
    if (chart_area.y2 >= 480) fail("full-screen chart", "runs off the screen");
    if (lv_area_get_height(&chart_area) <= 315) fail("full-screen chart", "not taller than with the range buttons");
    std::printf("full-screen chart: %d px high\n", static_cast<int>(lv_area_get_height(&chart_area)));
}

static void full_arrow_on(lv_obj_t *panel, lv_obj_t *chart, bool full) {
    if (!g_full_arrow) g_full_arrow = ChartFullScreenView::createArrow(panel, chart, full_icon_colour());
    ChartFullScreenView::placeArrow(g_full_arrow, panel, chart, objects.btn_back_1, full, full_icon_colour());
    lv_obj_remove_flag(g_full_arrow, LV_OBJ_FLAG_HIDDEN);
}

static void full_screen_off() {
    if (g_full_saved.panel) ChartFullScreenView::leave(g_full_host, g_full_saved);
    if (g_full_arrow) lv_obj_add_flag(g_full_arrow, LV_OBJ_FLAG_HIDDEN);
}

// As UiController::on_chart_fullscreen_event and sync_chart_fullscreen.
static void full_screen_on(lv_obj_t *panel, lv_obj_t *chart) {
    if (!g_full_host)
        g_full_host = ChartFullScreenView::createHost(objects.page_sensors_info, objects.container_settings_header_1);
    lv_obj_t *const top_bar_buttons[ChartFullScreenView::kTopBarButtons] = {
        objects.btn_back_1, objects.btn_info_graph, objects.btn_chart_period_prev, objects.btn_chart_period_next,
        objects.btn_set_altitude};
    if (ChartFullScreenView::enter(g_full_host, panel, chart, top_bar_buttons, g_full_saved) !=
        ChartFullScreenView::Enter::Entered)
        fail("full-screen chart", "layout");
}

// A one-line CO2 chart (24h, five-minute points) on its own page.
static void draw_co2_chart() {
    for (lv_obj_t *child = lv_obj_get_child(lv_obj_get_parent(objects.co2_info), 0); child;
         child = lv_obj_get_sibling(child, 1)) {
        if (child == objects.co2_info || child == objects.container_settings_header_1 ||
            child == objects.sensors_info_bg || child == g_full_host)
            continue;
        lv_obj_add_flag(child, LV_OBJ_FLAG_HIDDEN);
    }
    show(objects.co2_info, true);
    for (uint32_t i = 0; i < lv_obj_get_child_count(objects.co2_info); ++i)
        show(lv_obj_get_child(objects.co2_info, static_cast<int32_t>(i)), false);
    show(objects.co2_info_graph, true);
    for (lv_obj_t *button : {objects.btn_co2_range_1h, objects.btn_co2_range_3h, objects.btn_co2_range_24h,
                             objects.btn_co2_range_month, objects.btn_co2_range_year, objects.btn_co2_range_all}) {
        show(button, true);
        if (button == objects.btn_co2_range_24h) lv_obj_add_state(button, LV_STATE_CHECKED);
        else lv_obj_remove_state(button, LV_STATE_CHECKED);
    }
    lv_obj_t *chart = objects.chart_co2_info;
    while (lv_chart_series_t *s = lv_chart_get_series_next(chart, nullptr)) lv_chart_remove_series(chart, s);
    const lv_color_t card_bg = lv_obj_get_style_bg_color(objects.card_co2_pro, LV_PART_MAIN);
    const lv_color_t border = lv_obj_get_style_border_color(objects.card_co2_pro, LV_PART_MAIN);
    lv_chart_set_type(chart, LV_CHART_TYPE_LINE);
    lv_obj_set_style_bg_color(chart, card_bg, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(chart, LV_OPA_30, LV_PART_MAIN);
    lv_obj_set_style_border_color(chart, border, LV_PART_MAIN);
    lv_obj_set_style_border_width(chart, 1, LV_PART_MAIN);
    lv_obj_set_style_radius(chart, 12, LV_PART_MAIN);
    lv_obj_set_style_line_width(chart, 3, LV_PART_ITEMS);
    lv_obj_set_style_size(chart, 0, 0, LV_PART_INDICATOR);
    const uint32_t count = 288;
    lv_chart_set_point_count(chart, count);
    lv_chart_series_t *series = lv_chart_add_series(chart, lv_color_hex(0x00c853), LV_CHART_AXIS_PRIMARY_Y);
    for (uint32_t i = 0; i < count; ++i) {
        const double hour = i * 24.0 / count;
        const double busy = std::exp(-std::pow((hour - 19.5) / 2.0, 2.0)) + 0.6 * std::exp(-std::pow((hour - 8.0) / 1.2, 2.0));
        lv_chart_set_value_by_id(chart, series, i, static_cast<int32_t>(480 + 650 * busy + 25 * std::sin(i * 0.7)));
    }
    lv_chart_set_range(chart, LV_CHART_AXIS_PRIMARY_Y, 400, 1200);
    lv_chart_set_div_line_count(chart, 4, 15);
}

// ---- A long chart whose band dwarfs its line (docs/CHARTS_HISTORY.md,
// "Scale of the long charts") -------------------------------------------------
// Daniel's VOC Month chart of Dec 29, 2026: history only since Dec 28, the
// 3-hour line between 43 and 158, the two days' raw lows and highs reaching
// 483. The firmware's own ChartPlot, LongChartSeries::plotStepBand,
// ChartValueAxis and ChartBand; the CO2 page stands in for the VOC page.
static void draw_spiky_month_chart() {
    draw_co2_chart();
    lv_obj_t *chart = objects.chart_co2_info;
    while (lv_chart_series_t *s = lv_chart_get_series_next(chart, nullptr)) lv_chart_remove_series(chart, s);
    lv_obj_remove_state(objects.btn_co2_range_24h, LV_STATE_CHECKED);
    lv_obj_add_state(objects.btn_co2_range_month, LV_STATE_CHECKED);

    constexpr size_t kLinePoints = 240;  // 30 days of 3-hour points
    constexpr size_t kDays = 30;
    constexpr int64_t kDay = 24 * 3600;
    constexpr int64_t kSlot = 3 * 3600;
    // The last 13 slots (Dec 28 15:00 to Dec 29 ~10:30) have readings.
    const float values[13] = {61, 88, 158, 121, 96, 70, 52, 43, 49, 77, 112, 101, 94};
    std::vector<ChartPlot::Sample> line(kLinePoints);
    for (size_t i = 0; i < 13; ++i) {
        ChartPlot::Sample &s = line[kLinePoints - 14 + i];
        s.valid = s.has_range = true;
        s.mean = values[i];
        s.low = values[i] - 20;
        s.high = values[i] + 20;
    }
    std::vector<ChartPlot::Sample> band(kDays);
    std::vector<LongChartSeries::Span> spans(kDays);
    for (size_t d = 0; d < kDays; ++d) {
        spans[d].valid = true;
        spans[d].start = static_cast<int64_t>(d) * kDay;
        spans[d].end = spans[d].start + kDay;
    }
    band[kDays - 2] = {true, true, 90.0f, 1.0f, 483.0f};   // Dec 28: a few minutes at 483
    band[kDays - 1] = {true, true, 80.0f, 20.0f, 434.0f};  // Dec 29 so far

    ChartPlot::Options options;
    std::vector<int32_t> line_values(kLinePoints);
    ChartPlot::Stats stats = ChartPlot::plotLine(line.data(), kLinePoints, options, line_values.data());
    LongChartSeries::plotStepBand(band.data(), spans.data(), kDays, options, g_bands[0].points, stats);
    if (stats.scale_min != stats.min_value || stats.scale_max != stats.max_value)
        fail("the band widened a long chart's scale", "Month");
    ChartValueAxis::Limits limits;
    ChartValueAxis::Range range;
    if (!ChartValueAxis::fit(stats.scale_min, stats.scale_max, limits, range)) fail("no value axis", "Month");
    // Fitted to the line: 0-200 (step 50), not 0-800 as when the band set it.
    if (range.coord_min != 0 || range.coord_max != 200) fail("long chart scale is not the line's", "Month");

    const lv_color_t colour = lv_color_hex(0x00c853);
    lv_chart_set_point_count(chart, kLinePoints);
    lv_chart_series_t *series = lv_chart_add_series(chart, colour, LV_CHART_AXIS_PRIMARY_Y);
    for (size_t i = 0; i < kLinePoints; ++i)
        lv_chart_set_value_by_id(chart, series, static_cast<uint32_t>(i), line_values[i]);
    lv_chart_set_range(chart, LV_CHART_AXIS_PRIMARY_Y, range.coord_min, range.coord_max);
    lv_chart_set_div_line_count(chart, ChartValueAxis::kLabels, 7);
    g_bands[0].colour = colour;
    g_bands[0].pos_first = kSlot / 2;
    g_bands[0].pos_last = static_cast<int64_t>(kLinePoints - 1) * kSlot + kSlot / 2;
    g_bands[1].points.clear();

    lv_obj_t *container = lv_obj_get_parent(chart);
    lv_obj_t *overlay = lv_obj_create(container);
    lv_obj_remove_style_all(overlay);
    lv_obj_update_layout(chart);
    lv_obj_set_pos(overlay, lv_obj_get_x(chart), lv_obj_get_y(chart));
    lv_obj_set_size(overlay, lv_obj_get_width(chart), lv_obj_get_height(chart));
    lv_obj_move_to_index(overlay, lv_obj_get_index(chart));
    g_band_chart = chart;
    lv_obj_add_event_cb(overlay, &draw_bands, LV_EVENT_DRAW_MAIN, nullptr);

    const lv_color_t card_bg = lv_obj_get_style_bg_color(objects.card_co2_pro, LV_PART_MAIN);
    const lv_color_t border = lv_obj_get_style_border_color(objects.card_co2_pro, LV_PART_MAIN);
    const lv_color_t text = lv_obj_get_style_text_color(objects.label_temp_value_1, LV_PART_MAIN);
    char buf[48];
    std::snprintf(buf, sizeof(buf), "MAX %.0f idx", static_cast<double>(stats.max_value));
    add_badge(chart, LV_ALIGN_TOP_RIGHT, -8, 6, buf, card_bg, border, text);
    std::snprintf(buf, sizeof(buf), "MIN %.0f idx", static_cast<double>(stats.min_value));
    add_badge(chart, LV_ALIGN_BOTTOM_RIGHT, -8, -6, buf, card_bg, border, text);
}

// ---- Derived-reading charts (docs/CHARTS_HISTORY.md, "Derived readings") ---
//
// Stand-ins for UiController's drawing (select_humidity_info, the AQI case of
// the info page, update_derived_info_graph): the real page objects, made-up
// values. Zones as DerivedChart::zones gives them for the default thresholds.

enum class ZoneTone { Green, Yellow, Orange, Red };

struct DerivedLook {
    const char *title;
    const char *value;
    const char *unit;
    const char *format;      // MIN/NOW/MAX, as update_derived_info_graph builds it
    float point_scale;
    float y_min, y_max;
    uint8_t divisions;
    std::vector<float> bounds;  // zone edges, open ends +-1000
    std::vector<ZoneTone> tones;
};

static lv_color_t zone_colour(ZoneTone tone, lv_color_t chart_bg) {
    // UiController::resolve_graph_zone_color with color_green() etc.
    const uint32_t hex[] = {0x00c853, 0xffeb3b, 0xff9800, 0xff1100};
    return lv_color_mix(lv_color_hex(hex[static_cast<int>(tone)]), chart_bg, LV_OPA_40);
}

// The sensor page header as the info page sets it, with the chart/text
// button only when the page has a chart (sync_info_graph_button_state).
static void set_info_header(const DerivedLook &look, bool has_chart, bool chart_shown) {
    for (lv_obj_t *child = lv_obj_get_child(objects.page_sensors_info, 0); child; child = lv_obj_get_sibling(child, 1)) {
        if (child == objects.container_settings_header_1 || child == objects.sensors_info_bg) continue;
        lv_obj_add_flag(child, LV_OBJ_FLAG_HIDDEN);
    }
    lv_label_set_text(objects.label_sensor_info_title, look.title);
    lv_label_set_text(objects.label_sensor_value, look.value);
    lv_label_set_text(objects.label_sensor_info_unit, look.unit);
    show(objects.btn_set_altitude, false);
    show(objects.btn_chart_period_prev, false);
    show(objects.btn_chart_period_next, false);
    show(objects.btn_info_graph, has_chart);
    if (chart_shown) lv_obj_add_state(objects.btn_info_graph, LV_STATE_CHECKED);
    else lv_obj_remove_state(objects.btn_info_graph, LV_STATE_CHECKED);
}

static const lv_font_t *font18_for(const Language &language);

// The humidity chart's range row, laid out by the firmware's own code
// (UiController::sync_humidity_range_row, ui/RangeRowView.h).
static RangeRowView::Saved g_row_saved;
static RangeRowView::Row humidity_row() {
    RangeRowView::Row row;
    row.chart = objects.chart_rh_info;
    lv_obj_t *const ranges[] = {objects.btn_rh_range_1h, objects.btn_rh_range_3h, objects.btn_rh_range_24h,
                                objects.btn_rh_range_month, objects.btn_rh_range_year, objects.btn_rh_range_all};
    for (size_t i = 0; i < RangeRow::kMaxRangeButtons; ++i) {
        row.ranges[i] = ranges[i];
        row.labels[i] = RangeRowView::labelOf(ranges[i]);
    }
    row.pairs[0][0] = objects.btn_ah_info;
    row.pairs[0][1] = objects.btn_rh_info;
    row.pairs[1][0] = objects.btn_mr_info;
    row.pairs[1][1] = objects.btn_dp_info;
    return row;
}

static void lay_humidity_row(lv_obj_t *page, bool chart, size_t ranges, bool arrow, const Language &language) {
    const RangeRowView::Row row = humidity_row();
    if (!RangeRowView::capture(row, g_row_saved)) fail("humidity row", "buttons missing");
    const RangeRowView::Fonts fonts{font18_for(language), language.font14};
    if (!chart) {
        RangeRowView::restore(row, g_row_saved, fonts);
        return;
    }
    const bool mr_dp = page == objects.mr_info || page == objects.dp_info;
    if (!RangeRowView::apply(row, g_row_saved, ranges, mr_dp ? RangeRowView::Pair::MrDp : RangeRowView::Pair::RhAh,
                             arrow, fonts))
        fail("humidity row", "does not fit");
}

// The humidity group page for RH, AH, MR or DP: its pair buttons, its own
// text, and with the chart the RH chart panel moved in
// (sync_humidity_chart_host), the page's four band lines hidden and the range
// row laid out with `ranges` range buttons (3, or 6 with long-term history)
// and the full-screen arrow's room when `arrow`.
static void show_humidity_page(lv_obj_t *page, bool chart, std::initializer_list<lv_obj_t *> band_labels,
                               size_t ranges = 3, bool arrow = false) {
    const bool rh_ah = page == objects.ah_info || page == objects.rh_info;
    show(objects.humidity_info_rh_ah, rh_ah);
    show(objects.humidity_info_mr_dp, !rh_ah);
    for (lv_obj_t *other : {objects.rh_info, objects.ah_info, objects.mr_info, objects.dp_info})
        show(other, other == page);
    lv_obj_set_state(objects.btn_rh_info, LV_STATE_CHECKED, page == objects.rh_info);
    lv_obj_set_state(objects.btn_ah_info, LV_STATE_CHECKED, page == objects.ah_info);
    lv_obj_set_state(objects.btn_mr_info, LV_STATE_CHECKED, page == objects.mr_info);
    lv_obj_set_state(objects.btn_dp_info, LV_STATE_CHECKED, page == objects.dp_info);
    for (lv_obj_t *label : band_labels) show(label, !chart);
    if (page == objects.rh_info) show(objects.rh_info_thresholds, !chart);
    if (chart) {
        lv_obj_set_parent(objects.rh_info_graph, page);
        show(objects.rh_info_graph, true);
    } else {
        // Switch off: the panel stays on the RH page, as before.
        show(objects.rh_info_graph, false);
        lv_obj_set_parent(objects.rh_info_graph, objects.rh_info);
    }
    lay_humidity_row(page, chart, ranges, arrow, kLanguages[0]);
}

// The AQI page: the HCHO page's container with the AQI text; with the chart
// the HCHO panel shows and the AQI band lines give way (set_aqi_info_mode).
static void show_aqi_page(bool chart) {
    show(objects.hcho_info, true);
    show(objects.label_hcho_text, false);
    show(objects.hcho_info_thresholds, false);
    show(objects.label_aqi_text, true);
    show(objects.aqi_info_thresholds, !chart);
    show(objects.hcho_info_graph, chart);
}

static void draw_derived_chart(lv_obj_t *chart, std::initializer_list<lv_obj_t *> range_buttons, lv_obj_t *checked,
                               const std::vector<float> &values, const DerivedLook &look) {
    for (lv_obj_t *button : range_buttons) {
        show(button, true);
        if (button == checked) lv_obj_add_state(button, LV_STATE_CHECKED);
        else lv_obj_remove_state(button, LV_STATE_CHECKED);
    }
    lv_obj_clean(chart);
    while (lv_chart_series_t *s = lv_chart_get_series_next(chart, nullptr)) lv_chart_remove_series(chart, s);
    // UiController::apply_standard_info_chart_theme.
    const lv_color_t card_bg = lv_obj_get_style_bg_color(objects.card_co2_pro, LV_PART_MAIN);
    const lv_color_t border = lv_obj_get_style_border_color(objects.card_co2_pro, LV_PART_MAIN);
    const lv_color_t text = lv_obj_get_style_text_color(objects.label_temp_value_1, LV_PART_MAIN);
    const lv_color_t line_colour = lv_color_mix(border, text, LV_OPA_40);
    lv_chart_set_type(chart, LV_CHART_TYPE_LINE);
    lv_obj_set_style_bg_color(chart, card_bg, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(chart, LV_OPA_30, LV_PART_MAIN);
    lv_obj_set_style_border_color(chart, border, LV_PART_MAIN);
    lv_obj_set_style_border_width(chart, 1, LV_PART_MAIN);
    lv_obj_set_style_radius(chart, 12, LV_PART_MAIN);
    lv_obj_set_style_line_color(chart, lv_color_mix(border, card_bg, LV_OPA_50), LV_PART_MAIN);
    lv_obj_set_style_line_opa(chart, LV_OPA_50, LV_PART_MAIN);
    lv_obj_set_style_line_width(chart, 1, LV_PART_MAIN);
    lv_obj_set_style_line_width(chart, 3, LV_PART_ITEMS);
    lv_obj_set_style_line_opa(chart, LV_OPA_COVER, LV_PART_ITEMS);
    lv_obj_set_style_size(chart, 0, 0, LV_PART_INDICATOR);
    lv_chart_set_point_count(chart, static_cast<uint32_t>(values.size()));
    lv_chart_series_t *series = lv_chart_add_series(chart, line_colour, LV_CHART_AXIS_PRIMARY_Y);
    float lo = 1e9f, hi = -1e9f, now = NAN;
    for (size_t i = 0; i < values.size(); ++i) {
        const float v = values[i];
        // A missing input is a gap, never zero.
        lv_chart_set_value_by_id(chart, series, static_cast<uint32_t>(i),
                                 std::isfinite(v) ? static_cast<int32_t>(std::lround(v * look.point_scale)) : LV_CHART_POINT_NONE);
        if (!std::isfinite(v)) continue;
        lo = std::min(lo, v);
        hi = std::max(hi, v);
        now = v;
    }
    lv_chart_set_range(chart, LV_CHART_AXIS_PRIMARY_Y, static_cast<int32_t>(look.y_min * look.point_scale),
                       static_cast<int32_t>(look.y_max * look.point_scale));
    lv_chart_set_div_line_count(chart, look.divisions, 15);

    // Zone bands just below the chart (update_graph_zone_overlay).
    lv_obj_t *container = lv_obj_get_parent(chart);
    lv_obj_update_layout(chart);
    lv_obj_t *overlay = lv_obj_create(container);
    lv_obj_remove_style_all(overlay);
    lv_obj_set_pos(overlay, lv_obj_get_x(chart), lv_obj_get_y(chart));
    const int32_t width = lv_obj_get_width(chart), height = lv_obj_get_height(chart);
    lv_obj_set_size(overlay, width, height);
    lv_obj_set_style_radius(overlay, 12, LV_PART_MAIN);
    lv_obj_set_style_clip_corner(overlay, true, LV_PART_MAIN);
    lv_obj_move_to_index(overlay, lv_obj_get_index(chart));
    const float span = look.y_max - look.y_min;
    for (size_t i = 0; i < look.tones.size(); ++i) {
        const float low = std::max(look.bounds[i], look.y_min), high = std::min(look.bounds[i + 1], look.y_max);
        if (!(high > low)) continue;
        const int32_t top = static_cast<int32_t>(std::lround((look.y_max - high) / span * height));
        const int32_t bottom = static_cast<int32_t>(std::lround((look.y_max - low) / span * height));
        lv_obj_t *band = lv_obj_create(overlay);
        lv_obj_remove_style_all(band);
        lv_obj_set_pos(band, 0, top);
        lv_obj_set_size(band, width, bottom - top);
        lv_obj_set_style_bg_color(band, zone_colour(look.tones[i], card_bg), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(band, LV_OPA_30, LV_PART_MAIN);
    }

    // MIN/NOW/MAX (update_graph_stat_overlay_labels).
    char fmt[48], buf[48];
    const struct {
        const char *label;
        lv_align_t align;
        int x, y;
        float value;
    } chips[] = {{"MIN", LV_ALIGN_BOTTOM_LEFT, 8, -6, lo}, {"NOW", LV_ALIGN_TOP_LEFT, 8, 6, now},
                 {"MAX", LV_ALIGN_TOP_RIGHT, -8, 6, hi}};
    for (const auto &c : chips) {
        std::snprintf(fmt, sizeof(fmt), "%s %s", c.label, look.format);
        std::snprintf(buf, sizeof(buf), fmt, c.value);
        add_badge(chart, c.align, c.x, c.y, buf, card_bg, border, text);
    }
}

// Made-up values: `count` points `step_h` hours apart, a daily swing around
// `mean`, NaN from `gap_from` for `gap_len` points (a sensor missing).
static std::vector<float> derived_values(size_t count, double step_h, float mean, float swing, float wobble,
                                         size_t gap_from = 0, size_t gap_len = 0, bool whole = false) {
    std::vector<float> out(count);
    for (size_t i = 0; i < count; ++i) {
        const double h = i * step_h;
        float v = mean + swing * static_cast<float>(std::sin((h - 9.0) / 24.0 * 2.0 * M_PI)) +
                  wobble * static_cast<float>(std::sin(i * 0.9) * std::cos(i * 0.31));
        if (whole) v = std::round(v);
        out[i] = (i >= gap_from && i < gap_from + gap_len) ? NAN : v;
    }
    return out;
}

static DerivedLook dew_point_look() {
    return {kEn[K_SensorInfoTitleDp], "9.8", "\xC2\xB0" "C", "%.1f\xC2\xB0" "C", 10.0f, 6.0f, 14.0f, 4,
            {-1000, 5, 8, 10, 16, 18, 21, 1000},
            {ZoneTone::Red, ZoneTone::Orange, ZoneTone::Yellow, ZoneTone::Green, ZoneTone::Yellow, ZoneTone::Orange,
             ZoneTone::Red}};
}
static DerivedLook abs_humidity_look() {
    return {kEn[K_SensorInfoTitleAh], "8.7", "g/m\xC2\xB3", "%.1f g/m3", 10.0f, 6.0f, 12.0f, 3,
            {-1000, 4, 5, 7, 15, 18, 20, 1000},
            {ZoneTone::Red, ZoneTone::Orange, ZoneTone::Yellow, ZoneTone::Green, ZoneTone::Yellow, ZoneTone::Orange,
             ZoneTone::Red}};
}
static DerivedLook mold_risk_look() {
    return {kEn[K_SensorInfoTitleMr], "3", kEn[K_UnitIndex], "%.0f idx", 1.0f, 0.0f, 10.0f, 5,
            {-1000, 2.5f, 4.5f, 7.5f, 1000}, {ZoneTone::Green, ZoneTone::Yellow, ZoneTone::Orange, ZoneTone::Red}};
}
static DerivedLook aqi_look() {
    return {kEn[K_LabelAqi], "31", kEn[K_UnitIndex], "%.0f idx", 1.0f, 0.0f, 100.0f, 5,
            {-1000, 50, 75, 1000}, {ZoneTone::Green, ZoneTone::Yellow, ZoneTone::Red}};
}

static void set_derived_example(int which) {
    const auto rh_ranges = {objects.btn_rh_range_1h, objects.btn_rh_range_3h, objects.btn_rh_range_24h};
    const auto rh_ranges_long = {objects.btn_rh_range_1h, objects.btn_rh_range_3h, objects.btn_rh_range_24h,
                                 objects.btn_rh_range_month, objects.btn_rh_range_year, objects.btn_rh_range_all};
    const auto hcho_ranges = {objects.btn_hcho_range_1h, objects.btn_hcho_range_3h, objects.btn_hcho_range_24h};
    // Month, Year and Lifetime off except in the Month picture.
    for (lv_obj_t *b : {objects.btn_rh_range_month, objects.btn_rh_range_year, objects.btn_rh_range_all,
                        objects.btn_hcho_range_month, objects.btn_hcho_range_year, objects.btn_hcho_range_all})
        show(b, false);
    switch (which) {
        case 0: {  // Dew point, switch off: the author's text page.
            set_info_header(dew_point_look(), false, false);
            show_humidity_page(objects.dp_info, false, {objects.label_dp_excellent_1, objects.label_dp_acceptable_1,
                                                        objects.label_dp_uncomfortable_1, objects.label_dp_poor_1});
            break;
        }
        case 1: {  // Dew point 24h.
            const DerivedLook look = dew_point_look();
            set_info_header(look, true, true);
            show_humidity_page(objects.dp_info, true, {objects.label_dp_excellent_1, objects.label_dp_acceptable_1,
                                                       objects.label_dp_uncomfortable_1, objects.label_dp_poor_1});
            draw_derived_chart(objects.chart_rh_info, rh_ranges, objects.btn_rh_range_24h,
                               derived_values(288, 5.0 / 60.0, 10.0f, 1.6f, 0.25f, 150, 14), look);
            break;
        }
        case 2: {  // Absolute humidity 3h.
            const DerivedLook look = abs_humidity_look();
            set_info_header(look, true, true);
            show_humidity_page(objects.ah_info, true, {objects.label_ah_excellent, objects.label_ah_acceptable,
                                                       objects.label_ah_uncomfortable, objects.label_ah_poor});
            draw_derived_chart(objects.chart_rh_info, rh_ranges, objects.btn_rh_range_3h,
                               derived_values(36, 5.0 / 60.0, 8.8f, 0.4f, 0.3f), look);
            break;
        }
        case 3: {  // Mold risk Month, from the SD log's derived columns.
            for (lv_obj_t *b : {objects.btn_rh_range_month, objects.btn_rh_range_year, objects.btn_rh_range_all}) show(b, true);
            const DerivedLook look = mold_risk_look();
            set_info_header(look, true, true);
            show_humidity_page(objects.mr_info, true, {objects.label_rh_excellent_1, objects.label_rh_acceptable_1,
                                                       objects.label_rh_uncomfortable_1, objects.label_rh_poor_1}, 6);
            draw_derived_chart(objects.chart_rh_info, rh_ranges_long, objects.btn_rh_range_month,
                               derived_values(240, 3.0, 3.0f, 1.2f, 0.6f), look);
            break;
        }
        case 4: {  // AQI, switch off: the author's text page.
            set_info_header(aqi_look(), false, false);
            show_aqi_page(false);
            break;
        }
        case 5: {  // AQI 24h.
            const DerivedLook look = aqi_look();
            set_info_header(look, true, true);
            show_aqi_page(true);
            draw_derived_chart(objects.chart_hcho_info, hcho_ranges, objects.btn_hcho_range_24h,
                               derived_values(288, 5.0 / 60.0, 32.0f, 14.0f, 4.0f), look);
            break;
        }
        default:
            assert(false);
    }
}

// ---- The humidity range row (docs/CHARTS_HISTORY.md, "The humidity row") ---
// On the RH, AH, MR and DP pages with the chart on, in every language, with
// long-term history off and on (3 or 6 range buttons) and the full-screen
// arrow off and on: no two of the range buttons, the page's pair and the
// arrow overlap, every one lies on the row inside the chart's width and
// above the chart, and every range label fits inside its button.

static void set_range_texts(const Language &language) {
    const RangeRowView::Row row = humidity_row();
    lv_label_set_text_static(objects.label_btn_rh_range_month, language.texts[K_LabelChartRangeMonth]);
    lv_label_set_text_static(objects.label_btn_rh_range_year, language.texts[K_LabelChartRangeYear]);
    lv_label_set_text_static(objects.label_btn_rh_range_all, language.texts[K_LabelChartRangeLifetime]);
    // As UiLocalization::updateLanguageFonts: the 18 px body font.
    for (lv_obj_t *label : row.labels) lv_obj_set_style_text_font(label, font18_for(language), LV_PART_MAIN);
}

static bool inside(const lv_area_t &inner, const lv_area_t &outer) {
    return inner.x1 >= outer.x1 && inner.x2 <= outer.x2 && inner.y1 >= outer.y1 && inner.y2 <= outer.y2;
}

static void check_humidity_rows() {
    lv_obj_t *const pages[] = {objects.rh_info, objects.ah_info, objects.mr_info, objects.dp_info};
    const char *const page_names[] = {"RH", "AH", "MR", "DP"};
    const RangeRowView::Row row = humidity_row();
    // The generated places themselves collide (the bug this row fixes), so
    // the overlap test below can see it.
    show_humidity_page(objects.rh_info, true, {}, 6, false);
    for (lv_obj_t *button : row.ranges) show(button, true);
    RangeRowView::restore(row, g_row_saved, {font18_for(kLanguages[0]), kLanguages[0].font14});
    lv_obj_update_layout(objects.page_sensors_info);
    if (!overlaps(objects.btn_rh_range_all, objects.btn_ah_info)) fail("humidity row", "generated places no longer collide");
    size_t small_labels = 0;
    std::string small_where;
    for (const Language &language : kLanguages) {
        set_range_texts(language);
        for (size_t p = 0; p < 4; ++p) {
            for (const bool history : {false, true}) {
                for (const bool arrow : {false, true}) {
                    const size_t ranges = history ? 6 : 3;
                    for (size_t i = 0; i < RangeRow::kMaxRangeButtons; ++i) show(row.ranges[i], i < ranges);
                    show_humidity_page(pages[p], true, {}, ranges, false);
                    // The language's fonts, as the device lays out after a
                    // language change.
                    if (!RangeRowView::apply(row, g_row_saved, ranges,
                                             p >= 2 ? RangeRowView::Pair::MrDp : RangeRowView::Pair::RhAh, arrow,
                                             {font18_for(language), language.font14}))
                        fail("humidity row", "does not fit");
                    if (arrow) full_arrow_on(objects.rh_info_graph, objects.chart_rh_info, false);
                    else if (g_full_arrow) show(g_full_arrow, false);
                    lv_obj_update_layout(objects.page_sensors_info);

                    std::vector<lv_obj_t *> items;
                    for (size_t i = 0; i < ranges; ++i) items.push_back(row.ranges[i]);
                    lv_obj_t *const *pair = row.pairs[p >= 2 ? 1 : 0];
                    items.push_back(pair[0]);
                    items.push_back(pair[1]);
                    if (arrow) items.push_back(g_full_arrow);
                    lv_area_t chart;
                    lv_obj_get_coords(objects.chart_rh_info, &chart);
                    char what[96];
                    std::snprintf(what, sizeof(what), "%s page, history %s, arrow %s (%s)", page_names[p],
                                  history ? "on" : "off", arrow ? "on" : "off", language.name);
                    for (size_t a = 0; a < items.size(); ++a) {
                        if (lv_obj_has_flag(items[a], LV_OBJ_FLAG_HIDDEN)) fail("humidity row: hidden button", what);
                        lv_area_t area;
                        lv_obj_get_coords(items[a], &area);
                        if (area.x1 < chart.x1 || area.x2 > chart.x2) fail("humidity row: outside the chart's width", what);
                        if (area.y2 >= chart.y1) fail("humidity row: a button over the chart", what);
                        for (size_t b = a + 1; b < items.size(); ++b)
                            if (overlaps(items[a], items[b])) fail("humidity row: buttons overlap", what);
                    }
                    for (size_t i = 0; i < ranges; ++i) {
                        lv_area_t label, button;
                        lv_obj_get_coords(row.labels[i], &label);
                        lv_obj_get_coords(row.ranges[i], &button);
                        if (!inside(label, button)) fail("humidity row: range label outside its button", what);
                        if (lv_obj_get_style_text_font(row.labels[i], LV_PART_MAIN) == language.font14) {
                            ++small_labels;
                            if (small_where.find(language.name) == std::string::npos) {
                                small_where += std::string(small_where.empty() ? "" : ", ") + language.name + " \"" +
                                               lv_label_get_text(row.labels[i]) + "\"";
                            }
                        }
                    }
                }
            }
        }
    }
    std::printf("humidity row: 4 pages x history off/on x arrow off/on x %u languages fit; %u label(s) in 14 px (%s)\n",
                static_cast<unsigned>(sizeof(kLanguages) / sizeof(*kLanguages)), static_cast<unsigned>(small_labels),
                small_where.empty() ? "none" : small_where.c_str());
    set_range_texts(kLanguages[0]);
    if (g_full_arrow) show(g_full_arrow, false);
}

static DerivedLook rh_look() {
    return {kEn[K_SensorInfoTitleRh], "46", "%", "%.0f%%", 1.0f, 30.0f, 60.0f, 3,
            {-1000, 30, 40, 60, 70, 1000},
            {ZoneTone::Red, ZoneTone::Yellow, ZoneTone::Green, ZoneTone::Yellow, ZoneTone::Red}};
}

// The humidity row pictures: 41 dew point 3h with history on (the photo's
// case), 42 RH Month with history and the full-screen arrow on, 43 mold risk
// Year in Finnish with both on (the narrowest range buttons and the longest
// label, "Kuukausi").
static void set_humidity_row_example(int which) {
    const RangeRowView::Row row = humidity_row();
    const auto all = {objects.btn_rh_range_1h, objects.btn_rh_range_3h, objects.btn_rh_range_24h,
                      objects.btn_rh_range_month, objects.btn_rh_range_year, objects.btn_rh_range_all};
    const Language &language = which == 2 ? kLanguages[10] : kLanguages[0];
    set_range_texts(language);
    lv_obj_t *const page = which == 0 ? objects.dp_info : which == 1 ? objects.rh_info : objects.mr_info;
    const DerivedLook look = which == 0 ? dew_point_look() : which == 1 ? rh_look() : mold_risk_look();
    lv_obj_t *const checked = which == 0 ? objects.btn_rh_range_3h
                            : which == 1 ? objects.btn_rh_range_month
                                         : objects.btn_rh_range_year;
    set_info_header(look, true, true);
    const bool arrow = which != 0;
    show_humidity_page(page, true, {}, 6, false);
    if (!RangeRowView::apply(row, g_row_saved, 6,
                             page == objects.rh_info ? RangeRowView::Pair::RhAh : RangeRowView::Pair::MrDp, arrow,
                             {font18_for(language), language.font14}))
        fail("humidity row", "does not fit");
    for (lv_obj_t *label : {objects.label_rh_excellent_1, objects.label_rh_acceptable_1, objects.label_rh_uncomfortable_1,
                            objects.label_rh_poor_1, objects.label_dp_excellent_1, objects.label_dp_acceptable_1,
                            objects.label_dp_uncomfortable_1, objects.label_dp_poor_1})
        show(label, false);
    draw_derived_chart(objects.chart_rh_info, all, checked,
                       which == 0 ? derived_values(36, 5.0 / 60.0, 10.0f, 0.6f, 0.3f)
                                  : derived_values(240, 3.0, which == 1 ? 46.0f : 3.0f, which == 1 ? 6.0f : 1.2f, 0.6f),
                       look);
    if (arrow) full_arrow_on(objects.rh_info_graph, objects.chart_rh_info, false);
    else if (g_full_arrow) show(g_full_arrow, false);
}

// ---- The MORE settings page (docs/SETTINGS_MORE.md) --------------------------

static const lv_font_t *font18_for(const Language &language) {
    // As UiLocalization::bodyFont18.
    if (language.font14 == &ui_font_noto_sans_sc_reg_14) return &ui_font_noto_sans_sc_reg_18;
    if (language.font14 == &ui_font_noto_sans_jp_reg_14) return &ui_font_noto_sans_jp_reg_18;
    return &ui_font_jet_reg_18;
}

// ---- Top bar title (docs/CHARTS_HISTORY.md, "Top bar title") -----------------
// Placed by the firmware's own code (ui/ChartHeaderView.cpp), with the room
// worked out as UiController::sync_chart_period_header does.

static lv_obj_t *g_header_title = nullptr;

enum class HeaderMode { Period, Full };

static std::string fill_template(const char *tmpl, const char *month, const char *other_token, const char *other) {
    std::string out = tmpl;
    const auto put = [&out](const std::string &token, const char *value) {
        const size_t at = out.find(token);
        if (at == std::string::npos) fail("title template without", token.c_str());
        out.replace(at, token.size(), value);
    };
    put("{month}", month);
    put(other_token, other);
    return out;
}

// Every Month and Year period title a language can show: the window's first
// day in each month, its last day in the same or the next month (Month), or
// the same or the next month a year earlier (Year); widest days only.
static std::vector<ChartHeaderTitle::Text> period_titles(const Language &language) {
    const char *const *t = language.texts;
    std::vector<ChartHeaderTitle::Text> out;
    const auto add = [&out](const std::string &from, const std::string &to) {
        ChartHeaderTitle::Text text;
        if (!ChartHeaderTitle::periodText(from.c_str(), to.c_str(), text)) fail("period title", from.c_str());
        out.push_back(text);
    };
    for (int month = 0; month < 12; ++month) {
        const char *first = t[K_LabelMonthShort1 + month];
        const char *after = t[K_LabelMonthShort1 + (month + 1) % 12];
        for (const char *day_from : {"28", "30"}) {
            for (const char *day_to : {"29", "31"}) {
                add(fill_template(t[K_LabelChartDayTitle], first, "{day}", day_from),
                    fill_template(t[K_LabelChartDayTitle], after, "{day}", day_to));
                add(fill_template(t[K_LabelChartDayTitle], first, "{day}", day_from),
                    fill_template(t[K_LabelChartDayTitle], first, "{day}", day_to));
            }
        }
        add(fill_template(t[K_LabelChartPeriodTitle], after, "{year}", "2025"),
            fill_template(t[K_LabelChartPeriodTitle], first, "{year}", "2026"));
        add(fill_template(t[K_LabelChartPeriodTitle], first, "{year}", "2025"),
            fill_template(t[K_LabelChartPeriodTitle], first, "{year}", "2026"));
    }
    return out;
}

// The sensor names a top bar can show (UiControllerInfo) and the range names
// (graph_range_text).
static std::vector<const char *> sensor_names(const Language &language) {
    const char *const *t = language.texts;
    return {"CO2", "VOC", "NOx", "PM2.5", t[K_SensorInfoTitleTemperature], t[K_SensorInfoTitleFormaldehyde],
            t[K_SensorInfoTitleRh], t[K_SensorInfoTitleAh], t[K_SensorInfoTitleDp], t[K_SensorInfoTitleMr],
            t[K_LabelAqi]};
}

// As UiController::sync_chart_period_header: the room, the arrows (Period)
// and the title placed in the first form that fits. False when none fits.
static bool header_title(HeaderMode mode, const Language &language, const ChartHeaderTitle::Text &text,
                         ChartHeaderTitle::Form &form, ChartHeaderView::Span &span) {
    lv_obj_t *header = objects.container_settings_header_1;
    if (!g_header_title) {
        g_header_title = lv_label_create(header);
        lv_obj_remove_flag(g_header_title, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    }
    lv_obj_set_style_text_color(g_header_title, lv_obj_get_style_text_color(objects.label_sensor_info_title, LV_PART_MAIN),
                                LV_PART_MAIN);
    show(objects.label_sensor_info_title, false);
    if (mode == HeaderMode::Full) {
        show(objects.btn_chart_period_prev, false);
        show(objects.btn_chart_period_next, false);
        if (!ChartHeaderView::room(header, {objects.dot_sensor_info, objects.label_sensor_value,
                                            objects.label_sensor_info_unit},
                                   {g_full_arrow}, span))
            fail("top bar title", "no room in full screen");
    } else {
        ChartHeaderView::Span bar;
        if (!ChartHeaderView::room(header, {objects.dot_sensor_info, objects.label_sensor_value,
                                            objects.label_sensor_info_unit, objects.btn_set_altitude},
                                   {objects.btn_info_graph, objects.btn_back_1}, bar))
            fail("top bar title", "no room for the period");
        span = ChartHeaderView::placeArrows(objects.btn_chart_period_prev, objects.btn_chart_period_next, bar);
        show(objects.btn_chart_period_prev, true);
        show(objects.btn_chart_period_next, true);
        lv_obj_move_foreground(objects.btn_chart_period_prev);
        lv_obj_move_foreground(objects.btn_chart_period_next);
    }
    const ChartHeaderView::Fonts fonts{font18_for(language), language.font14};
    const bool fits = ChartHeaderView::place(g_header_title, span, fonts, text, form);
    show(g_header_title, true);
    return fits;
}

// A one-line text's width in `font`, measured on a scratch label.
static int32_t text_px(const char *text, const lv_font_t *font) {
    static lv_obj_t *scratch = nullptr;
    if (!scratch) {
        scratch = lv_label_create(lv_layer_top());
        lv_obj_add_flag(scratch, LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_set_style_text_font(scratch, font, LV_PART_MAIN);
    lv_label_set_text(scratch, text);
    lv_obj_update_layout(scratch);
    return lv_obj_get_width(scratch);
}

// The title clear of everything else shown in the top bar and inside it.
static void check_header_title(const char *what) {
    lv_obj_t *header = objects.container_settings_header_1;
    lv_obj_update_layout(header);
    lv_area_t bar, title;
    lv_obj_get_coords(header, &bar);
    lv_obj_get_coords(g_header_title, &title);
    if (title.y1 < bar.y1 || title.y2 > bar.y2 || title.x1 < bar.x1 || title.x2 > bar.x2)
        fail(what, "title outside the top bar");
    for (lv_obj_t *other : {objects.dot_sensor_info, objects.label_sensor_value, objects.label_sensor_info_unit,
                            objects.btn_set_altitude, objects.btn_chart_period_prev, objects.btn_chart_period_next,
                            objects.btn_info_graph, objects.btn_back_1, g_full_arrow}) {
        if (other && !lv_obj_has_flag(other, LV_OBJ_FLAG_HIDDEN) && overlaps(other, g_header_title))
            fail(what, "title overlaps a top-bar object");
    }
}

// Every language's every period title (Period) or every sensor's full-screen
// title on every range (Full) fits the top bar as it is set up now. Returns
// the widest one-line text seen and its language, to draw.
static void check_header_titles(HeaderMode mode, const char *what, std::string &widest, const Language *&widest_language) {
    int32_t widest_px = -1;
    const char *const short_ranges[] = {"1h", "3h", "24h"};
    for (const Language &language : kLanguages) {
        const std::vector<ChartHeaderTitle::Text> periods = period_titles(language);
        std::vector<ChartHeaderTitle::Text> texts;
        if (mode == HeaderMode::Period) {
            texts = periods;
        } else {
            const char *const *t = language.texts;
            for (const char *name : sensor_names(language)) {
                ChartHeaderTitle::Text text;
                for (const char *range : short_ranges) {
                    if (!ChartHeaderTitle::fullText(name, range, nullptr, text)) fail(what, name);
                    texts.push_back(text);
                }
                if (!ChartHeaderTitle::fullText(name, t[K_LabelChartRangeLifetime], nullptr, text)) fail(what, name);
                texts.push_back(text);
                for (const ChartHeaderTitle::Text &period : periods) {
                    for (int key : {K_LabelChartRangeMonth, K_LabelChartRangeYear}) {
                        if (!ChartHeaderTitle::fullText(name, t[key], period.one_line, text)) fail(what, name);
                        texts.push_back(text);
                    }
                }
            }
        }
        int counts[ChartHeaderTitle::kFormCount] = {};
        for (const ChartHeaderTitle::Text &text : texts) {
            ChartHeaderTitle::Form form;
            ChartHeaderView::Span span;
            if (!header_title(mode, language, text, form, span)) {
                std::fprintf(stderr, "%s, %s: no form fits %d px\n", what, language.name, static_cast<int>(span.width()));
                fail(what, text.one_line);
            }
            check_header_title(what);
            ++counts[static_cast<size_t>(form)];
            const int32_t px = text_px(text.one_line, font18_for(language));
            if (px > widest_px) {
                widest_px = px;
                widest = text.one_line;
                widest_language = &language;
            }
        }
        std::printf("%s, %s: %zu titles, %d in 18 px, %d in 14 px, %d on two lines\n", what, language.name,
                    texts.size(), counts[0], counts[1], counts[2]);
    }
}

// Draws one title in the top bar as it is set up now.
static void draw_header_title(HeaderMode mode, const Language &language, const char *one_line, const char *two_lines) {
    ChartHeaderTitle::Text text;
    std::snprintf(text.one_line, sizeof(text.one_line), "%s", one_line);
    std::snprintf(text.two_lines, sizeof(text.two_lines), "%s", two_lines);
    ChartHeaderTitle::Form form;
    ChartHeaderView::Span span;
    if (!header_title(mode, language, text, form, span)) fail("top bar title", one_line);
    check_header_title("top bar title");
    std::printf("top bar title \"%s\" (%s): form %d in %d px\n", one_line, language.name, static_cast<int>(form),
                static_cast<int>(span.width()));
}

// The sensor page's top bar for a sensor with its chart shown: dot, value,
// unit, chart/text and back as the info page sets them; pressure's altitude
// button when `altitude`. In full screen (`full`) the buttons stay as
// ChartFullScreenView::hideButtons left them.
static void set_chart_header(const char *name, const char *value, const char *unit, bool altitude, bool full) {
    lv_label_set_text(objects.label_sensor_info_title, name);
    lv_label_set_text(objects.label_sensor_value, value);
    lv_label_set_text(objects.label_sensor_info_unit, unit);
    for (lv_obj_t *obj : {objects.dot_sensor_info, objects.label_sensor_value, objects.label_sensor_info_unit})
        show(obj, true);
    if (full) return;
    show(objects.btn_info_graph, true);
    show(objects.btn_back_1, true);
    show(objects.btn_set_altitude, altitude);
    lv_obj_add_state(objects.btn_info_graph, LV_STATE_CHECKED);
}

// Back to the generated top bar: the sensor's name, no arrows, no title.
static void clear_chart_header() {
    if (g_header_title) show(g_header_title, false);
    show(objects.btn_chart_period_prev, false);
    show(objects.btn_chart_period_next, false);
    show(objects.btn_set_altitude, false);
    show(objects.label_sensor_info_title, true);
}

static void set_more_texts(const Language &language) {
    const char *const *t = language.texts;
    const lv_font_t *f14 = language.font14;
    const lv_font_t *f18 = font18_for(language);
    struct Text { lv_obj_t *label; Key key; const lv_font_t *font; };
    const Text texts[] = {
        {objects.label_btn_settings_more, K_LabelSettingsMore, f14},
        {objects.label_more_title, K_LabelMoreTitle, f18},
        {objects.label_btn_more_back, K_LabelDiagBack, f14},
        {objects.label_more_history_caption, K_LabelMoreHistoryCaption, f18},
        {objects.label_btn_more_history_log, K_LabelMoreHistoryLog, f18},
        {objects.label_btn_more_card_full, K_LabelMoreCardFullDelete, f18},
        {objects.label_more_restart, K_MsgMoreLogFailed, f14},
        {objects.label_more_charts_caption, K_LabelMoreChartsCaption, f18},
        {objects.label_btn_more_chart_band, K_LabelMoreChartBand, f18},
        {objects.label_btn_more_chart_axis, K_LabelMoreChartAxis, f18},
        {objects.label_btn_more_chart_full, K_LabelMoreChartFull, f18},
        {objects.label_btn_more_chart_derived, K_LabelMoreChartDerived, f18},
        {objects.label_btn_more_weather, K_LabelMoreWeather, f18},
        {objects.label_more_web_only, K_MsgMoreWebOnly, f14},
    };
    for (const Text &text : texts) {
        lv_obj_set_style_text_font(text.label, text.font, LV_PART_MAIN);
        lv_label_set_text(text.label, t[text.key]);
    }
}

// Every language: the MORE pill is one line inside its pill and clear of the
// title and LOG pill; each switch label (both card-full texts) is at most two
// lines inside its button; the notes fit beside the buttons on two lines.
static void check_more_page_texts() {
    lv_obj_t *switches[] = {objects.btn_more_history_log, objects.btn_more_card_full, objects.btn_more_chart_band,
                            objects.btn_more_chart_axis,
                            objects.btn_more_chart_full, objects.btn_more_chart_derived, objects.btn_more_weather};
    for (const Language &language : kLanguages) {
        assert(language.count == K_COUNT);
        set_more_texts(language);
        for (int pass = 0; pass < 2; ++pass) {
            if (pass == 1) lv_label_set_text(objects.label_btn_more_card_full, language.texts[K_LabelMoreCardFullStop]);
            lv_obj_update_layout(objects.page_settings_more);
            for (lv_obj_t *button : switches) {
                lv_obj_t *label = lv_obj_get_child(button, 0);
                if (text_lines(label) > 2) fail(language.name, lv_label_get_text(label));
                check_inside_card(button);
            }
        }
        for (lv_obj_t *note : {objects.label_more_restart, objects.label_more_web_only})
            if (text_lines(note) > 2) fail(language.name, lv_label_get_text(note));
        // The same note says why a switch was refused: no SD card, or the
        // history busy (the log-failed text is checked above).
        for (Key key : {K_MsgMoreCardRequired, K_MsgMoreLogBusy}) {
            lv_label_set_text(objects.label_more_restart, language.texts[key]);
            lv_obj_update_layout(objects.page_settings_more);
            if (text_lines(objects.label_more_restart) > 2) fail(language.name, language.texts[key]);
        }
        lv_obj_update_layout(objects.page_settings);
        if (text_lines(objects.label_btn_settings_more) != 1) fail(language.name, language.texts[K_LabelSettingsMore]);
        check_inside_card(objects.btn_settings_more);
        if (!left_of(objects.label_settings_title, objects.btn_settings_more) ||
            !left_of(objects.btn_settings_more, objects.log_status))
            fail(language.name, "MORE pill overlaps the header");
    }
}

// One of each state for the picture: history log, the band, the value
// scale, the full-screen chart, the derived-reading charts and weather on
// (the log running, so no note), the rest off.
static void set_more_example() {
    set_more_texts(kLanguages[0]);
    for (lv_obj_t *button : {objects.btn_more_history_log, objects.btn_more_card_full, objects.btn_more_chart_band,
                             objects.btn_more_chart_axis,
                             objects.btn_more_chart_full, objects.btn_more_chart_derived, objects.btn_more_weather}) {
        // UiController::apply_toggle_style.
        lv_obj_set_style_border_color(button, lv_color_hex(0x00c853), LV_PART_MAIN | LV_STATE_CHECKED);
        lv_obj_set_style_shadow_color(button, lv_color_hex(0x00c853), LV_PART_MAIN | LV_STATE_CHECKED);
    }
    for (lv_obj_t *button : {objects.btn_more_history_log, objects.btn_more_chart_band, objects.btn_more_chart_axis,
                             objects.btn_more_chart_full, objects.btn_more_chart_derived, objects.btn_more_weather})
        lv_obj_add_state(button, LV_STATE_CHECKED);
    show(objects.label_more_restart, false);
}

static void save_screen(size_t pixels, const std::filesystem::path &path) {
    FILE *out = std::fopen(path.string().c_str(), "wb");
    assert(out);
    std::fprintf(out, "P6\n800 480\n255\n");
    for (size_t pixel = 0; pixel < pixels; ++pixel) {
        lv_color_t rgb = ThemeColorStorage::decode(presented[pixel]);
        const uint8_t data[] = {rgb.red, rgb.green, rgb.blue};
        assert(std::fwrite(data, 1, 3, out) == 3);
    }
    std::fclose(out);
}

static void set_version_texts(const char *version, const char *about_format) {
    char label[AppVersion::kVersionLabelSize];
    std::snprintf(label, sizeof(label), "v%s", version);
    lv_label_set_text(objects.label_boot_ver, label);
    lv_label_set_text(objects.lbl_diag_app_ver, label);
    char about[256];
    std::snprintf(about, sizeof(about), about_format, version);
    lv_label_set_text(objects.container_about_text, about);
}

// The boot logo, boot diagnostics and About texts with the longest version any
// build may show (src/core/AppVersion.h), in every language: the boot line
// stays one line, the diagnostics value stops before the Sensors column and
// the About text ends above the QR code. Saves the three screens with a test
// build of the stack's longest branch name for the PR's pictures.
static void check_version_labels(lv_display_t *display, size_t pixels, const char *directory) {
    VersionLabelLayout::apply();
    const std::string prefix = "1.2.1-";
    const std::string suffix = "-d8e85f4-7-dual-i2c";
    const std::string longest =
        prefix + std::string(AppVersion::kDisplayVersionMaxLength - prefix.size() - suffix.size(), 'w') + suffix;
    assert(longest.size() == AppVersion::kDisplayVersionMaxLength);
    const bool about_hidden = lv_obj_has_flag(objects.container_about, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(objects.container_about, LV_OBJ_FLAG_HIDDEN);
    for (const Language &language : kLanguages) {
        set_version_texts(longest.c_str(), language.texts[K_LabelAboutTextFormat]);
        lv_screen_load(objects.page_settings);
        lv_refr_now(display);
        if (text_lines(objects.label_boot_ver) != 1) fail("boot version wraps", longest.c_str());
        lv_area_t a;
        lv_obj_update_layout(objects.lbl_diag_app_ver);
        lv_obj_get_coords(objects.lbl_diag_app_ver, &a);
        lv_area_t sensors;
        lv_obj_get_coords(objects.lbl_diag_sensors_title, &sensors);
        if (a.x2 >= sensors.x1) fail("diagnostics version reaches the Sensors column", longest.c_str());
        lv_obj_update_layout(objects.container_about_text);
        lv_obj_get_coords(objects.container_about_text, &a);
        lv_area_t qr;
        lv_obj_get_coords(objects.about_qr, &qr);
        if (a.y2 >= qr.y1) fail("about text reaches the QR code", language.name);
        check_inside_card(objects.card_about);
    }
    set_version_texts("1.2.1-charts-interval-publish-d8e85f4-7-dual-i2c", kEn[K_LabelAboutTextFormat]);
    const char *names[] = {"version-boot.ppm", "version-diag.ppm", "version-about.ppm"};
    lv_obj_t *screens[] = {objects.page_boot_logo, objects.page_boot_diag, objects.page_settings};
    for (size_t index = 0; index < 3; ++index) {
        lv_screen_load(screens[index]);
        lv_refr_now(display);
        assert(presented && flushed > 0);
        save_screen(pixels, std::filesystem::path(directory) / names[index]);
    }
    lv_label_set_text_static(objects.label_boot_ver, "v1.0.0");
    lv_label_set_text_static(objects.lbl_diag_app_ver, "v1.0.0");
    if (about_hidden) lv_obj_add_flag(objects.container_about, LV_OBJ_FLAG_HIDDEN);
}

// A switch refused without an SD card (UiController::sync_settings_more):
// every switch off and the note says a card is required.
static void set_more_card_required_example() {
    for (lv_obj_t *button : {objects.btn_more_history_log, objects.btn_more_card_full, objects.btn_more_chart_band,
                             objects.btn_more_chart_axis, objects.btn_more_chart_full, objects.btn_more_chart_derived,
                             objects.btn_more_weather})
        lv_obj_remove_state(button, LV_STATE_CHECKED);
    lv_label_set_text(objects.label_more_restart, kEn[K_MsgMoreCardRequired]);
    show(objects.label_more_restart, true);
}

// The history log could not switch because the history was busy: the
// switch is back off and the note says to try again.
static void set_more_log_busy_example() {
    set_more_card_required_example();
    lv_label_set_text(objects.label_more_restart, kEn[K_MsgMoreLogBusy]);
}


// ---- Multi-sensor chart (docs/CHARTS_HISTORY.md, "Multi-sensor chart") ------
// The header with every range on (1h to All), LINES and BACK, checked in
// every language; then the chart on Month, Year and All with three lines on
// two axes: temperature and the outdoor temperature on the left (one unit),
// CO2 on the right, drawn as UiController::draw_multi_chart does.

// As UiLocalization::updateLanguageFonts: every body font in the page
// swapped for the language's.
static void set_page_fonts(lv_obj_t *obj, const Language &language) {
    const lv_font_t *font = lv_obj_get_style_text_font(obj, LV_PART_MAIN);
    const bool is14 = font == &ui_font_jet_reg_14 || font == &ui_font_noto_sans_sc_reg_14 ||
                      font == &ui_font_noto_sans_jp_reg_14;
    const bool is18 = font == &ui_font_jet_reg_18 || font == &ui_font_noto_sans_sc_reg_18 ||
                      font == &ui_font_noto_sans_jp_reg_18;
    if (is14) lv_obj_set_style_text_font(obj, language.font14, LV_PART_MAIN);
    if (is18) lv_obj_set_style_text_font(obj, font18_for(language), LV_PART_MAIN);
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); ++i)
        set_page_fonts(lv_obj_get_child(obj, static_cast<int32_t>(i)), language);
}

static lv_obj_t *const *multi_header_buttons(size_t &count) {
    static lv_obj_t *buttons[8];
    lv_obj_t *const list[] = {objects.btn_multi_chart_range_1h,    objects.btn_multi_chart_range_3h,
                              objects.btn_multi_chart_range_24h,   objects.btn_multi_chart_range_month,
                              objects.btn_multi_chart_range_year,  objects.btn_multi_chart_range_all,
                              objects.btn_multi_chart_lines,       objects.btn_multi_chart_back};
    std::copy(std::begin(list), std::end(list), buttons);
    count = 8;
    return buttons;
}

static void set_multi_header_texts(const Language &language) {
    const char *const *t = language.texts;
    lv_label_set_text(objects.label_multi_chart_title, t[K_LabelMultiChartTitle]);
    lv_label_set_text(objects.label_btn_multi_chart_range_month, t[K_LabelChartRangeMonth]);
    lv_label_set_text(objects.label_btn_multi_chart_range_year, t[K_LabelChartRangeYear]);
    lv_label_set_text(objects.label_btn_multi_chart_range_all, t[K_LabelChartRangeLifetime]);
    lv_label_set_text(objects.label_btn_multi_chart_lines, t[K_LabelMultiChartLines]);
    lv_label_set_text(objects.label_btn_multi_chart_back, t[K_LabelDiagBack]);
    set_page_fonts(objects.page_multi_chart, language);
}

// Every header text on one line inside its button, nothing overlapping,
// everything inside the header, in every language.
static void check_multi_header() {
    lv_obj_t *header = objects.container_multi_chart_header;
    size_t count = 0;
    lv_obj_t *const *buttons = multi_header_buttons(count);
    for (size_t i = 0; i < count; ++i) show(buttons[i], true);
    for (const Language &language : kLanguages) {
        set_multi_header_texts(language);
        lv_obj_update_layout(objects.page_multi_chart);
        lv_area_t bar;
        lv_obj_get_coords(header, &bar);
        int32_t tightest = 1000;
        const char *tightest_text = "";
        std::vector<lv_obj_t *> shown = {objects.label_multi_chart_title};
        for (size_t i = 0; i < count; ++i) shown.push_back(buttons[i]);
        for (lv_obj_t *obj : shown) {
            lv_area_t a;
            lv_obj_get_coords(obj, &a);
            if (a.x1 < bar.x1 || a.x2 > bar.x2 || a.y1 < bar.y1 || a.y2 > bar.y2)
                fail("multi chart header: outside the header", language.name);
        }
        for (size_t i = 0; i < shown.size(); ++i)
            for (size_t j = i + 1; j < shown.size(); ++j)
                if (overlaps(shown[i], shown[j])) {
                    std::fprintf(stderr, "multi chart header, %s: objects %zu and %zu overlap\n", language.name, i, j);
                    fail("multi chart header overlap", language.name);
                }
        for (size_t i = 0; i < count; ++i) {
            lv_obj_t *label = lv_obj_get_child(buttons[i], 0);
            const char *text = lv_label_get_text(label);
            const int32_t room = lv_obj_get_content_width(buttons[i]);
            const int32_t px = text_px(text, lv_obj_get_style_text_font(label, LV_PART_MAIN));
            if (px > room || text_lines(label) != 1) {
                std::fprintf(stderr, "multi chart header, %s: \"%s\" is %d px in %d px\n", language.name, text,
                             static_cast<int>(px), static_cast<int>(room));
                fail("multi chart button text does not fit", text);
            }
            if (room - px < tightest) {
                tightest = room - px;
                tightest_text = text;
            }
        }
        std::printf("multi chart header, %s: fits; tightest \"%s\" with %d px to spare\n", language.name,
                    tightest_text, static_cast<int>(tightest));
    }
    set_multi_header_texts(kLanguages[0]);
}

static lv_obj_t *g_multi_axis_labels[2][MultiChartAxis::kDivisions + 1] = {};
static lv_obj_t *g_multi_time_labels[7] = {};
static lv_obj_t *g_multi_period_title = nullptr;

// One multi chart drawing. `range`: 0 Month (240 three-hour points), 1 Year
// (365 days), 2 All (60 weeks). `pick`: 0 temperature, outdoor and CO2; 1 the
// most lines two units allow (PM1, PM2.5, PM4, PM10 and CO2, CO, optional
// gas); 2 every line at once, a check of the colours only (the chart allows
// two units, so the device never shows this).
static void draw_multi_chart_example(int range, int pick = 0) {
    const size_t points = range == 0 ? 240 : range == 1 ? 365 : 60;
    const double step_h = range == 0 ? 3.0 : range == 1 ? 24.0 : 168.0;
    lv_obj_t *buttons[] = {objects.btn_multi_chart_range_month, objects.btn_multi_chart_range_year,
                           objects.btn_multi_chart_range_all};
    size_t count = 0;
    lv_obj_t *const *all_buttons = multi_header_buttons(count);
    for (size_t i = 0; i < count; ++i) {
        show(all_buttons[i], true);
        lv_obj_remove_state(all_buttons[i], LV_STATE_CHECKED);
    }
    lv_obj_add_state(buttons[range], LV_STATE_CHECKED);
    show(objects.container_multi_chart_lines, false);
    show(objects.label_multi_chart_message, false);
    show(objects.container_multi_chart_legend, true);

    lv_obj_t *chart = objects.chart_multi_chart;
    while (lv_chart_series_t *s = lv_chart_get_series_next(chart, nullptr)) lv_chart_remove_series(chart, s);
    const lv_color_t card_bg = lv_obj_get_style_bg_color(objects.card_co2_pro, LV_PART_MAIN);
    const lv_color_t border = lv_obj_get_style_border_color(objects.card_co2_pro, LV_PART_MAIN);
    const lv_color_t text = lv_obj_get_style_text_color(objects.label_temp_value_1, LV_PART_MAIN);
    lv_chart_set_type(chart, LV_CHART_TYPE_LINE);
    lv_obj_set_style_bg_color(chart, card_bg, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(chart, LV_OPA_30, LV_PART_MAIN);
    lv_obj_set_style_border_color(chart, border, LV_PART_MAIN);
    lv_obj_set_style_border_width(chart, 1, LV_PART_MAIN);
    lv_obj_set_style_line_color(chart, lv_color_mix(border, card_bg, LV_OPA_50), LV_PART_MAIN);
    lv_obj_set_style_line_width(chart, 3, LV_PART_ITEMS);
    lv_obj_set_style_size(chart, 0, 0, LV_PART_INDICATOR);
    lv_chart_set_div_line_count(chart, MultiChartAxis::kDivisions + 1, 13);
    lv_chart_set_point_count(chart, static_cast<uint32_t>(points));

    // UiController::kMultiSeriesStyles: the colours of MultiChartPalette.
    struct Line {
        const char *name;
        uint32_t colour;
        int axis; // 0 left, 1 right
        float mean, swing, spread;
    };
    const uint32_t *pal = MultiChartPalette::kColours;
    std::vector<Line> lines;
    const char *unit_left = "\xC2\xB0" "C";
    const char *unit_right = "ppm";
    if (pick == 0) {
        lines = {{kEn[K_SensorInfoTitleTemperature], pal[1], 0, 21.5f, 0.8f, 0.6f},
                 {kEn[K_LabelTempOutdoor], kOutdoorTempLineColour, 0, 2.0f, 6.0f, 1.5f},
                 {"CO2", pal[0], 1, 650.0f, 180.0f, 40.0f}};
    } else if (pick == 1) {
        // The PM lines run close together, as they do on a real device.
        unit_left = "\xC2\xB5g/m\xC2\xB3";
        lines = {{"PM1", pal[9], 0, 8.0f, 3.0f, 1.0f},   {"PM2.5", pal[10], 0, 11.0f, 4.0f, 1.2f},
                 {"PM4", pal[11], 0, 13.0f, 4.5f, 1.4f}, {"PM10", pal[12], 0, 15.0f, 5.0f, 1.6f},
                 {"CO2", pal[0], 1, 650.0f, 180.0f, 40.0f}, {"CO", pal[4], 1, 120.0f, 60.0f, 20.0f},
                 {"Gas", pal[13], 1, 300.0f, 90.0f, 30.0f}};
    } else {
        unit_left = "";
        unit_right = "";
        const char *names[] = {"CO2", "Temp", "RH", "Pres", "CO", "VOC", "NOx", "HCHO",
                               "PM0.5", "PM1", "PM2.5", "PM4", "PM10", "Gas", "Out"};
        for (size_t i = 0; i < MultiChartPalette::kCount; ++i)
            lines.push_back({names[i], pal[i], 0, 10.0f + 6.0f * static_cast<float>(i), 3.0f, 0.8f});
    }
    const size_t line_count = lines.size();
    std::vector<std::vector<ChartPlot::Sample>> samples(line_count, std::vector<ChartPlot::Sample>(points));
    for (size_t l = 0; l < line_count; ++l) {
        for (size_t i = 0; i < points; ++i) {
            const double hours = (i + 0.5) * step_h;
            // Month: the day and week swings; Year and All average those
            // out, so they get slower made-up swings (weeks, a season).
            const double shape_h = range == 0 ? hours : hours / (range == 1 ? 9.7 : 61.3);
            samples[l][i] = day_sample(shape_h, lines[l].mean, lines[l].swing, lines[l].spread);
            // A year's swing for the outdoor line; a few weeks before the
            // card went in are empty on All.
            if (pick == 0 && l == 1 && range > 0) samples[l][i].mean += 10.0f * static_cast<float>(std::sin(hours / 8760.0 * 2 * M_PI));
            if (range == 2 && i < 6) samples[l][i].valid = false;
        }
    }
    lv_obj_update_layout(objects.card_multi_chart);
    for (int axis = 0; axis < 2; ++axis) {
        float low = 0, high = 0;
        bool any = false;
        std::vector<int32_t> values(points);
        for (size_t l = 0; l < line_count; ++l) {
            if (lines[l].axis != axis) continue;
            const ChartPlot::Stats st = ChartPlot::plotLine(samples[l].data(), points, ChartPlot::Options{}, values.data());
            // The line alone sets the scale (no band on this chart).
            low = any ? std::min(low, st.scale_min) : st.scale_min;
            high = any ? std::max(high, st.scale_max) : st.scale_max;
            any = true;
        }
        MultiChartAxis::Axis fit;
        if (!any) {
            for (lv_obj_t *label : g_multi_axis_labels[axis]) if (label) show(label, false);
            continue;
        }
        if (!MultiChartAxis::fit(low, high, fit)) fail("multi chart", "no axis");
        const lv_chart_axis_t chart_axis = axis == 0 ? LV_CHART_AXIS_PRIMARY_Y : LV_CHART_AXIS_SECONDARY_Y;
        lv_chart_set_range(chart, chart_axis, static_cast<int32_t>(std::lround(fit.min * fit.scale)),
                                static_cast<int32_t>(std::lround(fit.max() * fit.scale)));
        ChartPlot::Options options;
        options.point_scale = fit.scale;
        for (size_t l = 0; l < line_count; ++l) {
            if (lines[l].axis != axis) continue;
            ChartPlot::plotLine(samples[l].data(), points, options, values.data());
            lv_chart_series_t *series = lv_chart_add_series(chart, lv_color_hex(lines[l].colour), chart_axis);
            for (size_t i = 0; i < points; ++i) lv_chart_set_value_by_id(chart, series, static_cast<uint32_t>(i), values[i]);
        }
        // UiController::place_multi_axis_labels.
        const lv_coord_t cx = lv_obj_get_x(chart), cy = lv_obj_get_y(chart);
        const lv_coord_t cw = lv_obj_get_width(chart), ch = lv_obj_get_height(chart);
        char buf[16];
        for (int i = 0; i <= MultiChartAxis::kDivisions; ++i) {
            lv_obj_t *&label = g_multi_axis_labels[axis][i];
            if (!label) {
                label = lv_label_create(objects.card_multi_chart);
                lv_obj_set_width(label, 56);
                lv_obj_set_style_text_font(label, &ui_font_jet_reg_14, LV_PART_MAIN);
                lv_obj_set_style_text_align(label, axis == 0 ? LV_TEXT_ALIGN_RIGHT : LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
                lv_obj_set_style_text_color(label, text, LV_PART_MAIN);
            }
            show(label, true);
            std::snprintf(buf, sizeof(buf), "%.*f", static_cast<int>(fit.decimals),
                          static_cast<double>(fit.min + fit.step * static_cast<float>(i)));
            lv_label_set_text(label, buf);
            lv_obj_update_layout(label);
            const lv_coord_t y = cy + (ch * (MultiChartAxis::kDivisions - i)) / MultiChartAxis::kDivisions -
                                 lv_obj_get_height(label) / 2;
            lv_obj_set_pos(label, axis == 0 ? cx - 4 - 56 : cx + cw + 4, y);
        }
    }
    lv_label_set_text(objects.label_multi_chart_unit_left, unit_left);
    lv_label_set_text(objects.label_multi_chart_unit_right, unit_right);

    // Calendar labels under the chart, as fill_calendar_ticks shows them.
    const char *month_ticks[] = {"1", "6", "11", "16", "21", "26"};
    const char *year_ticks[] = {"Feb", "Apr", "Jun", "Aug", "Oct", "Dec"};
    const char *all_ticks[] = {"Q4 2025", "Q1 2026", "Q2 2026", "Q3 2026", "Q4 2026"};
    const char *const *ticks = range == 0 ? month_ticks : range == 1 ? year_ticks : all_ticks;
    const size_t tick_count = range == 2 ? 5 : 6;
    for (size_t i = 0; i < 7; ++i) {
        lv_obj_t *&label = g_multi_time_labels[i];
        if (!label) {
            label = lv_label_create(objects.card_multi_chart);
            lv_obj_set_style_text_font(label, &ui_font_jet_reg_14, LV_PART_MAIN);
            lv_obj_set_style_text_color(label, text, LV_PART_MAIN);
        }
        show(label, i < tick_count);
        if (i >= tick_count) continue;
        lv_label_set_text(label, ticks[i]);
        lv_obj_update_layout(label);
        const lv_coord_t x = lv_obj_get_x(chart) + lv_obj_get_width(chart) * (2 * static_cast<int>(i) + 1) /
                                                       (2 * static_cast<int>(tick_count));
        lv_obj_set_pos(label, x - lv_obj_get_width(label) / 2, lv_obj_get_y(chart) + lv_obj_get_height(chart) + 4);
    }

    // The legend: one chip per line (UiController::add_multi_series_chip).
    lv_obj_clean(objects.container_multi_chart_legend);
    for (const Line &line : lines) {
        lv_obj_t *chip = lv_obj_create(objects.container_multi_chart_legend);
        lv_obj_remove_style_all(chip);
        lv_obj_set_size(chip, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_style_pad_all(chip, 6, LV_PART_MAIN);
        lv_obj_set_style_pad_column(chip, 8, LV_PART_MAIN);
        lv_obj_set_flex_flow(chip, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(chip, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_t *dot = lv_obj_create(chip);
        lv_obj_remove_style_all(dot);
        lv_obj_set_size(dot, 12, 12);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_bg_color(dot, lv_color_hex(line.colour), LV_PART_MAIN);
        lv_obj_t *name = lv_label_create(chip);
        lv_obj_set_style_text_font(name, &ui_font_jet_reg_14, LV_PART_MAIN);
        lv_obj_set_style_text_color(name, text, LV_PART_MAIN);
        lv_label_set_text(name, line.name);
    }

    // The period row (UiController::sync_multi_period_row): Month and Year
    // only, the window between ‹ ›.
    lv_obj_t *row = objects.container_multi_chart_period;
    show(row, range != 2);
    if (range != 2) {
        lv_obj_update_layout(row);
        const ChartHeaderView::Span whole{0, lv_obj_get_content_width(row)};
        const ChartHeaderView::Span span =
            ChartHeaderView::placeArrows(objects.btn_multi_chart_period_prev, objects.btn_multi_chart_period_next, whole);
        show(objects.btn_multi_chart_period_prev, true);
        show(objects.btn_multi_chart_period_next, range == 1);  // Month: the window holding today
        if (!g_multi_period_title) {
            g_multi_period_title = lv_label_create(row);
            lv_obj_remove_flag(g_multi_period_title, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
        }
        lv_obj_set_style_text_color(g_multi_period_title, text, LV_PART_MAIN);
        ChartHeaderTitle::Text title;
        if (range == 0) {
            if (!ChartHeaderTitle::periodText("Nov 30", "Dec 29", title)) fail("multi period", "Month");
        } else if (!ChartHeaderTitle::periodText(fill_template(kEn[K_LabelChartPeriodTitle], "Dec", "{year}", "2025").c_str(),
                                                 fill_template(kEn[K_LabelChartPeriodTitle], "Dec", "{year}", "2026").c_str(),
                                                 title)) {
            fail("multi period", "Year");
        }
        ChartHeaderTitle::Form form;
        if (!ChartHeaderView::place(g_multi_period_title, span, {&ui_font_jet_reg_18, &ui_font_jet_reg_14}, title, form))
            fail("multi period title does not fit", title.one_line);
    }
    check_inside_card(objects.card_multi_chart);
    lv_obj_update_layout(objects.card_multi_chart);
    // The period row clear of the unit labels and the plot.
    if (range != 2) {
        for (lv_obj_t *other : {objects.label_multi_chart_unit_left, objects.label_multi_chart_unit_right, chart})
            if (overlaps(row, other)) fail("multi chart period row", "overlaps a unit label or the chart");
    }
}

// Every language's every Month and Year title fits the period row between
// the arrows (UiController::sync_multi_period_row).
static void check_multi_period_titles() {
    lv_obj_t *row = objects.container_multi_chart_period;
    show(row, true);
    lv_obj_update_layout(row);
    const ChartHeaderView::Span whole{0, lv_obj_get_content_width(row)};
    const ChartHeaderView::Span span =
        ChartHeaderView::placeArrows(objects.btn_multi_chart_period_prev, objects.btn_multi_chart_period_next, whole);
    lv_obj_t *label = lv_label_create(row);
    for (const Language &language : kLanguages) {
        int counts[ChartHeaderTitle::kFormCount] = {};
        for (const ChartHeaderTitle::Text &text : period_titles(language)) {
            ChartHeaderTitle::Form form;
            if (!ChartHeaderView::place(label, span, {font18_for(language), language.font14}, text, form)) {
                std::fprintf(stderr, "multi chart period, %s: no form fits %d px\n", language.name,
                             static_cast<int>(span.width()));
                fail("multi chart period title", text.one_line);
            }
            ++counts[static_cast<size_t>(form)];
        }
        std::printf("multi chart period, %s: %d in 18 px, %d in 14 px, %d on two lines (%d px)\n", language.name,
                    counts[0], counts[1], counts[2], static_cast<int>(span.width()));
    }
    lv_obj_delete(label);
}

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    std::filesystem::create_directories(argv[1]);
    // Every old RGB565 preference must survive a LVGL 9 load/save round trip.
    for (uint32_t value = 0; value <= 0xffff; ++value)
        assert(ThemeColorStorage::encode(ThemeColorStorage::decode(value)) == value);
    assert(ThemeColorStorage::encode(lv_color_hex(0xff0000)) == 0xf800);
    assert(ThemeColorStorage::encode(lv_color_hex(0x00ff00)) == 0x07e0);
    assert(ThemeColorStorage::encode(lv_color_hex(0x0000ff)) == 0x001f);

    lv_init();
    lv_log_register_print_cb(log_message);
    std::vector<uint16_t> first(800 * 480), second(first.size());
    lv_display_t *display = lv_display_create(800, 480);
    assert(display);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display, first.data(), second.data(), first.size() * 2,
                           LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(display, flush);
    create_screens();
    check_version_labels(display, first.size(), argv[1]);
    assert(objects.label_co2_warmup);
    assert(lv_obj_has_flag(objects.label_co2_warmup, LV_OBJ_FLAG_HIDDEN));
    // Weather off: the generated card is the owner's, the split all hidden.
    for (lv_obj_t *obj : {objects.label_temp_in_title, objects.label_temp_in_value, objects.label_temp_in_unit,
                          objects.dot_temp_in, objects.line_temp_split, objects.label_temp_out_title,
                          objects.label_temp_out_value, objects.label_temp_out_unit, objects.dot_temp_out,
                          objects.label_temp_out_message})
        assert(lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN));
    lv_obj_t *screens[] = {objects.page_boot_logo, objects.page_boot_diag,
        objects.page_main_pro, objects.page_settings, objects.page_wifi,
        objects.page_theme, objects.page_clock, objects.page_co2_calib,
        objects.page_auto_night_mode, objects.page_backlight, objects.page_mqtt,
        objects.page_sensors_info, objects.page_dac_settings,
        objects.page_fw_update, objects.page_diag, objects.page_main_pro,
        objects.page_main_pro, objects.page_main_pro, objects.page_main_pro,
        objects.page_sensors_info, objects.page_sensors_info, objects.page_settings,
        objects.page_settings_more,
        objects.page_sensors_info, objects.page_sensors_info, objects.page_sensors_info,
        objects.page_sensors_info, objects.page_sensors_info,
        objects.page_settings_more, objects.page_settings_more,
        objects.page_sensors_info, objects.page_sensors_info, objects.page_sensors_info,
        objects.page_sensors_info, objects.page_sensors_info, objects.page_sensors_info,
        objects.page_sensors_info, objects.page_sensors_info, objects.page_sensors_info,
        objects.page_sensors_info, objects.page_sensors_info, objects.page_sensors_info,
        objects.page_sensors_info, objects.page_sensors_info,
        objects.page_multi_chart, objects.page_multi_chart, objects.page_multi_chart,
        objects.page_multi_chart, objects.page_multi_chart};
    for (size_t index = 0; index < sizeof(screens) / sizeof(*screens); ++index) {
        assert(screens[index]);
        if (index == 15) {
            const auto co2 = UiCo2CardPresentation::resolve(false, true);
            assert(co2.warmup && !co2.show_value && !co2.show_unit);
            lv_obj_remove_flag(objects.label_co2_warmup, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(objects.label_co2_value_1, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(objects.label_co2_unit_1, LV_OBJ_FLAG_HIDDEN);
        }
        if (index == 16) {
            // Weather on (docs/WEATHER.md): the CO2 card back to normal, the
            // temperature card split; every language's texts fit.
            lv_obj_add_flag(objects.label_co2_warmup, LV_OBJ_FLAG_HIDDEN);
            lv_obj_remove_flag(objects.label_co2_value_1, LV_OBJ_FLAG_HIDDEN);
            lv_obj_remove_flag(objects.label_co2_unit_1, LV_OBJ_FLAG_HIDDEN);
            check_split_card_texts();
            set_split("21.6", "7.3", WeatherApi::Status::Ok, "");
        }
        if (index == 17) set_split("21.6", "-12.5", WeatherApi::Status::Ok, "");
        if (index == 18) set_split("21.6", "", WeatherApi::Status::ServiceError, kEn[K_MsgWeatherServiceError]);
        if (index == 19) draw_temp_chart(288, 5.0 / 60.0, 288, 5.0 / 60.0, objects.btn_temp_range_24h);  // 24h: five-minute points
        if (index == 20) draw_temp_chart(240, 3.0, 30, 24.0, objects.btn_temp_range_month);               // Month: 30 days
        if (index == 21) {
            // Settings with the MORE pill, then the MORE page itself.
            check_more_page_texts();
            set_more_texts(kLanguages[0]);
        }
        if (index == 22) set_more_example();
        // Full-screen chart switch on (docs/CHARTS_HISTORY.md): the arrow on
        // the normal page, then the chart full screen, for temperature (24h
        // and Month) and CO2; then the switch off again, as before.
        if (index == 23) {
            draw_temp_chart(288, 5.0 / 60.0, 288, 5.0 / 60.0, objects.btn_temp_range_24h);
            full_arrow_on(objects.temperature_info_graph, objects.chart_temp_info, false);
        }
        if (index == 24) {
            full_screen_on(objects.temperature_info_graph, objects.chart_temp_info);
            draw_temp_chart(288, 5.0 / 60.0, 288, 5.0 / 60.0, objects.btn_temp_range_24h);
            show(g_full_host, true);
            ChartFullScreenView::hideButtons(g_full_saved);  // after the page's own drawing, as the device
            full_arrow_on(objects.temperature_info_graph, objects.chart_temp_info, true);
            set_chart_header(kEn[K_SensorInfoTitleTemperature], "21.6", "\u00b0C", false, true);
            draw_header_title(HeaderMode::Full, kLanguages[0], "Temperature | 24h", "Temperature\n24h");
        }
        if (index == 25) {
            draw_temp_chart(240, 3.0, 30, 24.0, objects.btn_temp_range_month);
            show(g_full_host, true);
            ChartFullScreenView::hideButtons(g_full_saved);  // after the page's own drawing, as the device
            full_arrow_on(objects.temperature_info_graph, objects.chart_temp_info, true);
            set_chart_header(kEn[K_SensorInfoTitleTemperature], "21.6", "\u00b0C", false, true);
            draw_header_title(HeaderMode::Full, kLanguages[0], "Temperature | Month | Nov 30 \u2013 Dec 29",
                              "Temperature | Month\nNov 30 \u2013 Dec 29");
        }
        if (index == 26) {
            full_screen_off();
            full_screen_on(objects.co2_info_graph, objects.chart_co2_info);
            draw_co2_chart();
            ChartFullScreenView::hideButtons(g_full_saved);
            full_arrow_on(objects.co2_info_graph, objects.chart_co2_info, true);
            set_chart_header("CO2", "488", "ppm", false, true);
            draw_header_title(HeaderMode::Full, kLanguages[0], "CO2 | 24h", "CO2\n24h");
        }
        if (index == 27) {
            full_screen_off();
            clear_chart_header();
            draw_co2_chart();
            full_arrow_on(objects.co2_info_graph, objects.chart_co2_info, false);
        }
        // The MORE page again, with a switch refused for want of an SD card.
        if (index == 28) set_more_card_required_example();
        if (index == 29) set_more_log_busy_example();
        // Derived-reading charts (docs/CHARTS_HISTORY.md): dew point with the
        // switch off, then on (24h); absolute humidity 3h; mold risk Month;
        // AQI with the switch off, then on (24h).
        if (index >= 30 && index <= 35) set_derived_example(static_cast<int>(index) - 30);
        // The top bar's title (docs/CHARTS_HISTORY.md, "Top bar title"): every
        // language's every Month and Year title fits between the ‹ › arrows
        // on the CO2 page and on the pressure page (whose altitude button
        // leaves the least room), and every sensor's full-screen title on
        // every range fits beside the dot and value. Each draws the CO2
        // Month example, then the widest title found.
        if (index == 36 || index == 37) {
            const bool pressure = index == 37;
            full_screen_off();
            draw_co2_chart();
            lv_obj_remove_state(objects.btn_co2_range_24h, LV_STATE_CHECKED);
            lv_obj_add_state(objects.btn_co2_range_month, LV_STATE_CHECKED);
            set_chart_header(pressure ? "Pressure" : "CO2", pressure ? "1013" : "488", pressure ? "hPa" : "ppm",
                             pressure, false);
            std::string widest;
            const Language *widest_language = &kLanguages[0];
            check_header_titles(HeaderMode::Period, pressure ? "pressure period title" : "CO2 period title", widest,
                                widest_language);
            if (pressure) {
                const std::string dash = " \u2013 ";
                const size_t at = widest.find(dash);
                const std::string two = widest.substr(0, at) + " \u2013\n" + widest.substr(at + dash.size());
                draw_header_title(HeaderMode::Period, *widest_language, widest.c_str(), two.c_str());
            } else {
                draw_header_title(HeaderMode::Period, kLanguages[0], "Nov 30 \u2013 Dec 29", "Nov 30 \u2013\nDec 29");
            }
        }
        if (index == 38 || index == 39) {
            full_screen_off();
            clear_chart_header();
            full_screen_on(objects.co2_info_graph, objects.chart_co2_info);
            draw_co2_chart();
            lv_obj_remove_state(objects.btn_co2_range_24h, LV_STATE_CHECKED);
            lv_obj_add_state(objects.btn_co2_range_month, LV_STATE_CHECKED);
            ChartFullScreenView::hideButtons(g_full_saved);
            full_arrow_on(objects.co2_info_graph, objects.chart_co2_info, true);
            set_chart_header("CO2", "488", "ppm", false, true);
            if (index == 38) {
                draw_header_title(HeaderMode::Full, kLanguages[0], "CO2 | Month | Nov 30 \u2013 Dec 29",
                                  "CO2 | Month\nNov 30 \u2013 Dec 29");
            } else {
                std::string widest;
                const Language *widest_language = &kLanguages[0];
                check_header_titles(HeaderMode::Full, "full-screen title", widest, widest_language);
                // The widest is "name | range | period": two lines break
                // before the period.
                const size_t at = widest.rfind(" | ");
                const std::string two = widest.substr(0, at) + "\n" + widest.substr(at + 3);
                draw_header_title(HeaderMode::Full, *widest_language, widest.c_str(), two.c_str());
            }
        }
        if (index == 40) {
            // A long chart whose band dwarfs its line, full screen.
            full_screen_off();
            clear_chart_header();
            full_screen_on(objects.co2_info_graph, objects.chart_co2_info);
            draw_spiky_month_chart();
            ChartFullScreenView::hideButtons(g_full_saved);
            full_arrow_on(objects.co2_info_graph, objects.chart_co2_info, true);
            set_chart_header("VOC", "94", "idx", false, true);
            draw_header_title(HeaderMode::Full, kLanguages[0], "VOC | Month | Nov 30 \u2013 Dec 29",
                              "VOC | Month\nNov 30 \u2013 Dec 29");
        }
        if (index >= 41 && index <= 43) {
            full_screen_off();
            clear_chart_header();
            if (index == 41) check_humidity_rows();
            set_humidity_row_example(static_cast<int>(index) - 41);
        }
        // The multi-sensor chart on Month, Year and All (docs/CHARTS_HISTORY.md):
        // first the header in every language and every period title.
        if (index == 44) {
            check_multi_header();
            check_multi_period_titles();
        }
        if (index >= 44 && index <= 46) draw_multi_chart_example(static_cast<int>(index) - 44);
        // Month with the most lines two units allow, then every colour at once.
        if (index == 47 || index == 48) draw_multi_chart_example(0, index == 47 ? 1 : 2);
        lv_screen_load(screens[index]);
        if (index == 31 || index == 33) {
            // Dew point and mold risk charts: the MR/DP buttons clear of the chart.
            lv_obj_update_layout(objects.page_sensors_info);
            lv_area_t chart_area;
            lv_obj_get_coords(objects.chart_rh_info, &chart_area);
            for (lv_obj_t *button : {objects.btn_mr_info, objects.btn_dp_info}) {
                lv_area_t a;
                lv_obj_get_coords(button, &a);
                if (a.y2 >= chart_area.y1 && a.x2 >= chart_area.x1) fail("pair button over the chart", "MR/DP");
            }
        }
        if (index == 23 || index == 27) {
            lv_obj_t *panel = index == 23 ? objects.temperature_info_graph : objects.co2_info_graph;
            lv_obj_t *chart = index == 23 ? objects.chart_temp_info : objects.chart_co2_info;
            check_full_layout(panel, chart, index == 23 ? objects.btn_temp_range_all : objects.btn_co2_range_all, false);
        }
        if ((index >= 24 && index <= 26) || (index >= 38 && index <= 40)) {
            const bool co2 = index == 26 || index >= 38;
            check_full_layout(co2 ? objects.co2_info_graph : objects.temperature_info_graph,
                              co2 ? objects.chart_co2_info : objects.chart_temp_info,
                              co2 ? objects.btn_co2_range_all : objects.btn_temp_range_all, true);
        }
        lv_refr_now(display);
        assert(presented && flushed > 0);
        auto path = std::filesystem::path(argv[1]) / (std::to_string(index) + ".ppm");
        FILE *out = std::fopen(path.string().c_str(), "wb");
        assert(out);
        std::fprintf(out, "P6\n800 480\n255\n");
        for (size_t pixel = 0; pixel < first.size(); ++pixel) {
            lv_color_t rgb = ThemeColorStorage::decode(presented[pixel]);
            const uint8_t data[] = {rgb.red, rgb.green, rgb.blue};
            assert(std::fwrite(data, 1, 3, out) == 3);
        }
        std::fclose(out);
    }
    // No lv_display_delete()/lv_deinit() here: deleting the About page's QR
    // codes in LVGL 9.6.0 logs an error and so stops the check. The QR code
    // destructor frees the canvas buffer but leaves the canvas pointing at it,
    // then the canvas destructor drops that pointer from the image cache
    // (widgets/qrcode/lv_qrcode.c, widgets/canvas/lv_canvas.c). Nothing is
    // checked after the last screen, and the process ends here.
    std::puts("All 15 generated screens, CO2 warmup, the weather-on temperature card in every language and the "
              "two-line temperature chart, Settings with MORE and the MORE page in every language, and the full-screen chart arrow and layout "
              "(temperature 24h and Month, CO2), the top bar title on the CO2 and pressure pages and in full screen in every language, the MORE page with the SD-card-required and history-busy notes, the derived-reading pages (switch off and charts), a Month chart whose band dwarfs its line (scale fitted to the line, band cut at the plot), and the humidity range row on the RH, AH, MR and DP pages (history and arrow off and on, every language), and the multi-sensor chart header in every language and the chart on Month, Year and All, with the most lines two units allow, and with every line colour rendered; the longest version fits the boot, diagnostics and About texts; all 65536 saved RGB565 colors round-trip.");
}
