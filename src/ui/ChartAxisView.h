// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <lvgl.h>
#include <stddef.h>
#include <stdint.h>

#include "ui/ChartTags.h"
#include "ui/ChartValueAxis.h"

// Draws a single-sensor chart's value axis and pins its MAX/MIN/NOW tags
// (docs/CHARTS_HISTORY.md, "Value axis"), using ChartValueAxis for the
// numbers and ChartTags for where the tags go.
namespace ChartAxisView {

// The chart's left and right edges in its parent as the layout made them,
// before the axis took its margin.
struct Frame {
    int32_t left = 0;
    int32_t right = 0;
};

// Moves the chart's left edge right by the labels' margin (the right edge
// stays), then puts one label per grid line on its left. Labels missing or
// under another parent are made in the chart's parent. The caller sets the
// chart's range to range.coord_min..coord_max and ChartValueAxis::kLabels
// horizontal grid lines. False, with nothing moved, when a label does not
// fit its buffer or the frame is narrower than the margin.
bool placeValueAxis(lv_obj_t *chart, const Frame &frame, const ChartValueAxis::Range &range, const char *unit,
                    const lv_font_t *font, lv_color_t colour, lv_obj_t *(&labels)[ChartValueAxis::kLabels]);

// One line's tags, in ChartTags order: MAX, MIN, NOW.
constexpr size_t kTagsPerLine = 3;
struct Line {
    lv_chart_series_t *series = nullptr;
    lv_obj_t *tags[kTagsPerLine] = {nullptr, nullptr, nullptr};
    lv_obj_t **dots = nullptr; // kTagsPerLine dots, made in the chart when missing
    lv_color_t dot_colour;
};

enum class PinResult : uint8_t {
    Pinned,
    NoValues,   // no line has a drawn point: tags left where they are, dots hidden
    BadInput,   // a missing chart, series or tag, or too many lines
    Shifted,    // a series drawn from a start point other than 0
    NoRoom,     // ChartTags found no free spot: tags and dots hidden
};

// Pins each line's tags to its highest, lowest and last drawn points, with a
// dot on each, clear of every line of the chart and of the chart's other
// shown children (the two-line chart's legend, the hold hint). A tag may sit
// in the chart's padding, past the top or bottom grid line; the value axis
// is never widened for it. A line
// without drawn points keeps its tags where they are and hides its dots.
PinResult pinTags(lv_obj_t *chart, Line *lines, size_t line_count);

// Puts obj, a child of chart, at the free spot nearest the top middle (y
// top_px), clear of every line of the chart and of its other shown children
// (the tags and their dots). NoRoom leaves obj hidden.
PinResult placeClear(lv_obj_t *chart, lv_obj_t *obj, int32_t top_px);

// A child's rectangle in its parent's content coordinates.
ChartTags::Rect childRect(lv_obj_t *child);

} // namespace ChartAxisView
