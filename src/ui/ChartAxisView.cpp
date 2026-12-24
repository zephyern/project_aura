// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/ChartAxisView.h"

#include <vector>

namespace ChartAxisView {

namespace {

constexpr size_t kMaxLines = ChartTags::kMaxTags / kTagsPerLine;
constexpr size_t kLabelCapacity = 24;
// Most series a chart the tags or hint sit on has (the two-line chart has 2).
constexpr size_t kMaxDrawnLines = 4;

const ChartTags::Kind kKinds[kTagsPerLine] = {ChartTags::Kind::Max, ChartTags::Kind::Min, ChartTags::Kind::Now};

bool usable(lv_obj_t *obj) {
    return obj && lv_obj_is_valid(obj);
}

lv_obj_t *ensureDot(lv_obj_t *chart, lv_obj_t *&dot) {
    if (!usable(dot) || lv_obj_get_parent(dot) != chart) {
        dot = lv_obj_create(chart);
        lv_obj_remove_style_all(dot);
        lv_obj_clear_flag(dot, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
        lv_obj_set_size(dot, ChartTags::kDotPx, ChartTags::kDotPx);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
    }
    return dot;
}

void hideDots(Line &line, lv_obj_t *chart) {
    if (!line.dots) return;
    for (size_t i = 0; i < kTagsPerLine; ++i) {
        lv_obj_t *&dot = line.dots[i];
        if (usable(dot) && lv_obj_get_parent(dot) == chart) lv_obj_add_flag(dot, LV_OBJ_FLAG_HIDDEN);
    }
}

} // namespace

bool placeValueAxis(lv_obj_t *chart, const Frame &frame, const ChartValueAxis::Range &range, const char *unit,
                    const lv_font_t *font, lv_color_t colour, lv_obj_t *(&labels)[ChartValueAxis::kLabels]) {
    if (!usable(chart) || !font) return false;
    lv_obj_t *parent = lv_obj_get_parent(chart);
    if (!parent) return false;
    char texts[ChartValueAxis::kLabels][kLabelCapacity];
    for (uint8_t i = 0; i < ChartValueAxis::kLabels; ++i) {
        if (!ChartValueAxis::formatLabel(ChartValueAxis::labelValue(range.axis, i), range.axis.decimals, unit,
                                         texts[i], sizeof(texts[i]))) {
            return false;
        }
    }
    int32_t widest = 0;
    for (uint8_t i = 0; i < ChartValueAxis::kLabels; ++i) {
        lv_obj_t *&label = labels[i];
        if (!usable(label) || lv_obj_get_parent(label) != parent) {
            label = lv_label_create(parent);
            lv_obj_clear_flag(label, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
        }
        lv_obj_set_style_text_font(label, font, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_text_color(label, colour, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_label_set_text(label, texts[i]);
        lv_obj_clear_flag(label, LV_OBJ_FLAG_HIDDEN);
        lv_obj_update_layout(label);
        const int32_t w = lv_obj_get_width(label);
        if (w > widest) widest = w;
    }
    const int32_t margin = ChartValueAxis::marginFor(widest);
    const int32_t width = frame.right - frame.left - margin;
    if (width <= 0) return false;
    lv_obj_set_x(chart, frame.left + margin);
    lv_obj_set_width(chart, width);
    lv_obj_update_layout(chart);

    const int32_t edge = lv_obj_get_style_border_width(chart, LV_PART_MAIN);
    const int32_t top = lv_obj_get_y(chart) + edge + lv_obj_get_style_pad_top(chart, LV_PART_MAIN);
    const int32_t height = lv_obj_get_content_height(chart);
    const int32_t right = lv_obj_get_x(chart) - ChartValueAxis::kLabelGapPx;
    constexpr int32_t kLast = ChartValueAxis::kLabels - 1;
    for (uint8_t i = 0; i < ChartValueAxis::kLabels; ++i) {
        lv_obj_t *label = labels[i];
        // Label i sits on grid line i from the bottom, where lv_chart draws it.
        const int32_t line_y = top + (height * (kLast - i)) / kLast;
        lv_obj_set_pos(label, right - lv_obj_get_width(label), line_y - lv_obj_get_height(label) / 2);
    }
    return true;
}

ChartTags::Rect childRect(lv_obj_t *child) {
    lv_obj_update_layout(child);
    return ChartTags::Rect{lv_obj_get_x(child), lv_obj_get_y(child), lv_obj_get_width(child),
                           lv_obj_get_height(child)};
}

namespace {

// Every line of the chart as drawn, in content coordinates.
struct ChartLines {
    std::vector<ChartTags::Point> points[kMaxDrawnLines];
    ChartTags::Polyline lines[kMaxDrawnLines];
    size_t count = 0;
};

PinResult readLines(lv_obj_t *chart, ChartLines &out) {
    const uint32_t point_count = lv_chart_get_point_count(chart);
    const int32_t border = lv_obj_get_style_border_width(chart, LV_PART_MAIN);
    const int32_t content_x = lv_obj_get_style_pad_left(chart, LV_PART_MAIN) + border;
    const int32_t content_y = lv_obj_get_style_pad_top(chart, LV_PART_MAIN) + border;
    out.count = 0;
    for (lv_chart_series_t *series = lv_chart_get_series_next(chart, nullptr); series;
         series = lv_chart_get_series_next(chart, series)) {
        if (out.count == kMaxDrawnLines) return PinResult::BadInput;
        if (lv_chart_get_x_start_point(chart, series) != 0) return PinResult::Shifted;
        const int32_t *ys = lv_chart_get_series_y_array(chart, series);
        if (!ys) return PinResult::BadInput;
        std::vector<ChartTags::Point> &pts = out.points[out.count];
        pts.resize(point_count);
        for (uint32_t i = 0; i < point_count; ++i) {
            lv_point_t p;
            lv_chart_get_point_pos_by_id(chart, series, i, &p);
            pts[i] = ChartTags::Point{p.x - content_x, ys[i] == LV_CHART_POINT_NONE ? ChartTags::kNoPoint
                                                                                   : p.y - content_y};
        }
        out.lines[out.count] = ChartTags::Polyline{pts.data(), pts.size()};
        ++out.count;
    }
    return PinResult::Pinned;
}

// Where a tag or the hint may go: the plot and the chart's padding around
// it, inside the border, in content coordinates. A tag may so sit past the
// top or bottom grid line rather than the axis being widened for it.
ChartTags::Rect placementArea(lv_obj_t *chart) {
    const int32_t left = lv_obj_get_style_pad_left(chart, LV_PART_MAIN);
    const int32_t right = lv_obj_get_style_pad_right(chart, LV_PART_MAIN);
    const int32_t top = lv_obj_get_style_pad_top(chart, LV_PART_MAIN);
    const int32_t bottom = lv_obj_get_style_pad_bottom(chart, LV_PART_MAIN);
    return ChartTags::Rect{-left, -top, lv_obj_get_content_width(chart) + left + right,
                           lv_obj_get_content_height(chart) + top + bottom};
}

bool skipped(lv_obj_t *child, lv_obj_t *const *skip, size_t skip_count) {
    for (size_t i = 0; i < skip_count; ++i) {
        if (skip[i] == child) return true;
    }
    return false;
}

// The chart's shown children other than skip: what a tag or the hint
// must stay clear of.
void shownChildren(lv_obj_t *chart, lv_obj_t *const *skip, size_t skip_count, std::vector<ChartTags::Rect> &out) {
    out.clear();
    const uint32_t n = lv_obj_get_child_count(chart);
    for (uint32_t i = 0; i < n; ++i) {
        lv_obj_t *child = lv_obj_get_child(chart, static_cast<int32_t>(i));
        if (!child || lv_obj_has_flag(child, LV_OBJ_FLAG_HIDDEN) || skipped(child, skip, skip_count)) continue;
        out.push_back(childRect(child));
    }
}

} // namespace

PinResult pinTags(lv_obj_t *chart, Line *lines, size_t line_count) {
    if (!usable(chart) || !lines || line_count == 0 || line_count > kMaxLines) return PinResult::BadInput;
    for (size_t l = 0; l < line_count; ++l) {
        if (!lines[l].series || !lines[l].dots) return PinResult::BadInput;
        for (lv_obj_t *tag : lines[l].tags) {
            if (!usable(tag) || lv_obj_get_parent(tag) != chart) return PinResult::BadInput;
        }
    }
    // A dot on the first or last point reaches past the plot's edge into the
    // chart's padding; a scrollable chart would then grow a scrollbar and
    // could be dragged sideways. Nothing in a chart is meant to scroll.
    lv_obj_clear_flag(chart, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_update_layout(chart);
    const uint32_t count = lv_chart_get_point_count(chart);
    // lv_chart_get_point_pos_by_id counts from the chart's outer top-left
    // (padding and border included); tags and dots are aligned in its content
    // area, so take the padding and border off.
    const int32_t border = lv_obj_get_style_border_width(chart, LV_PART_MAIN);
    const int32_t content_x = lv_obj_get_style_pad_left(chart, LV_PART_MAIN) + border;
    const int32_t content_y = lv_obj_get_style_pad_top(chart, LV_PART_MAIN) + border;

    ChartTags::Tag tags[ChartTags::kMaxTags];
    lv_obj_t *tag_objs[ChartTags::kMaxTags];
    lv_obj_t *dot_objs[ChartTags::kMaxTags];
    // This call's own tags and dots, which are not in the way of themselves.
    lv_obj_t *own[3 * ChartTags::kMaxTags];
    size_t own_count = 0;
    size_t n = 0;
    for (size_t l = 0; l < line_count; ++l) {
        Line &line = lines[l];
        for (size_t k = 0; k < kTagsPerLine; ++k) {
            own[own_count++] = line.tags[k];
            if (usable(line.dots[k])) own[own_count++] = line.dots[k];
        }
        if (lv_chart_get_x_start_point(chart, line.series) != 0) return PinResult::Shifted;
        const int32_t *ys = lv_chart_get_series_y_array(chart, line.series);
        ChartTags::Extremes e;
        if (!ChartTags::extremes(ys, count, LV_CHART_POINT_NONE, e)) {
            hideDots(line, chart);
            continue;
        }
        const size_t index[kTagsPerLine] = {e.max_index, e.min_index, e.last_index};
        for (size_t k = 0; k < kTagsPerLine; ++k) {
            lv_point_t p;
            lv_chart_get_point_pos_by_id(chart, line.series, static_cast<uint32_t>(index[k]), &p);
            lv_obj_update_layout(line.tags[k]);
            tags[n].kind = kKinds[k];
            tags[n].anchor = ChartTags::Point{p.x - content_x, p.y - content_y};
            tags[n].w = lv_obj_get_width(line.tags[k]);
            tags[n].h = lv_obj_get_height(line.tags[k]);
            tag_objs[n] = line.tags[k];
            dot_objs[n] = ensureDot(chart, line.dots[k]);
            lv_obj_set_style_bg_color(dot_objs[n], line.dot_colour, LV_PART_MAIN | LV_STATE_DEFAULT);
            ++n;
        }
    }
    if (n == 0) return PinResult::NoValues;
    ChartLines drawn;
    const PinResult read = readLines(chart, drawn);
    if (read != PinResult::Pinned) return read;
    // Dots made just now are this call's own too.
    for (size_t i = 0; i < n; ++i) {
        if (!skipped(dot_objs[i], own, own_count)) own[own_count++] = dot_objs[i];
    }
    std::vector<ChartTags::Rect> blocked;
    shownChildren(chart, own, own_count, blocked);
    ChartTags::Point at[ChartTags::kMaxTags];
    const ChartTags::PlaceResult placed =
        ChartTags::place(tags, n, placementArea(chart), blocked.data(), blocked.size(), drawn.lines, drawn.count, at);
    if (placed != ChartTags::PlaceResult::Placed) {
        // No tag rather than a tag on the line.
        for (size_t i = 0; i < n; ++i) {
            lv_obj_add_flag(tag_objs[i], LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(dot_objs[i], LV_OBJ_FLAG_HIDDEN);
        }
        return placed == ChartTags::PlaceResult::NoRoom ? PinResult::NoRoom : PinResult::BadInput;
    }
    for (size_t i = 0; i < n; ++i) {
        const ChartTags::Rect dot = ChartTags::dotRect(tags[i].anchor);
        lv_obj_align(dot_objs[i], LV_ALIGN_TOP_LEFT, dot.x, dot.y);
        lv_obj_clear_flag(dot_objs[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(dot_objs[i]);
        lv_obj_align(tag_objs[i], LV_ALIGN_TOP_LEFT, at[i].x, at[i].y);
        lv_obj_clear_flag(tag_objs[i], LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(tag_objs[i]);
    }
    return PinResult::Pinned;
}

PinResult placeClear(lv_obj_t *chart, lv_obj_t *obj, int32_t top_px) {
    if (!usable(chart) || !usable(obj) || lv_obj_get_parent(obj) != chart) return PinResult::BadInput;
    // The hint may sit in the chart's padding; as in pinTags, that must not
    // make the chart scroll.
    lv_obj_clear_flag(chart, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_update_layout(chart);
    lv_obj_update_layout(obj);
    ChartLines drawn;
    const PinResult read = readLines(chart, drawn);
    if (read != PinResult::Pinned) {
        lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
        return read;
    }
    std::vector<ChartTags::Rect> avoid;
    lv_obj_t *const self[] = {obj};
    shownChildren(chart, self, 1, avoid);
    const int32_t plot_w = lv_obj_get_content_width(chart);
    const int32_t w = lv_obj_get_width(obj);
    const ChartTags::Rect want{(plot_w - w) / 2, top_px, w, lv_obj_get_height(obj)};
    ChartTags::Point at;
    const ChartTags::PlaceResult placed =
        ChartTags::findSpot(want, placementArea(chart), avoid.data(), avoid.size(), drawn.lines, drawn.count, at);
    if (placed != ChartTags::PlaceResult::Placed) {
        lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
        return placed == ChartTags::PlaceResult::NoRoom ? PinResult::NoRoom : PinResult::BadInput;
    }
    lv_obj_align(obj, LV_ALIGN_TOP_LEFT, at.x, at.y);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(obj);
    return PinResult::Pinned;
}

} // namespace ChartAxisView
