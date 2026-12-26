// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stddef.h>
#include <stdint.h>

// Where the MAX, MIN and NOW tags of a single-sensor chart go
// (docs/CHARTS_HISTORY.md, "Value axis"). Each tag points at a drawn point:
// MAX above the highest one, MIN below the lowest, NOW beside the last. No
// tag ever covers a line: every spot is checked against each line's
// segments, kept kLineClearPx away. Tags never change the value axis: they
// go where they fit, which may be past the top or bottom grid line into the
// chart's padding (the placement area). A tag that would leave the area
// slides back inside it, and no two tags overlap. Pixel coordinates are the
// plot's own: (0, 0) is the top-left of the grid, so a spot in the padding
// above it has a negative y.
namespace ChartTags {

// Side of the dot drawn on each tagged point.
constexpr int32_t kDotPx = 8;
// Space between a point and its tag (our pick: 8 px, 4 px past the dot).
constexpr int32_t kGapPx = 8;
// Space kept between a tag and any line (our pick; lines are 3 px wide).
constexpr int32_t kLineClearPx = 3;
// Space kept between two tags.
constexpr int32_t kSpacingPx = 4;
// Search step when no spot next to the point is free.
constexpr int32_t kScanStepPx = 2;
// Most tags on one chart: three per line, two lines.
constexpr size_t kMaxTags = 6;
// A line point that is not drawn (a gap): its y.
constexpr int32_t kNoPoint = INT32_MIN;

enum class Kind : uint8_t { Max, Min, Now };

struct Point {
    int32_t x = 0;
    int32_t y = 0;
};

struct Rect {
    int32_t x = 0;
    int32_t y = 0;
    int32_t w = 0;
    int32_t h = 0;
};

struct Tag {
    Kind kind = Kind::Now;
    Point anchor;  // the tagged point
    int32_t w = 0; // the tag's size
    int32_t h = 0;
};

// One drawn line: its points left to right (x never decreasing), y kNoPoint
// for a gap. Segments join neighbouring drawn points, as lv_chart draws them.
struct Polyline {
    const Point *points = nullptr;
    size_t count = 0;
};

// The drawn points a line's tags pin to.
struct Extremes {
    size_t min_index = 0;
    size_t max_index = 0;
    size_t last_index = 0;
};

// Highest, lowest and last of the n values in ys, skipping `none` (a gap).
// The first of equal highs or lows wins. False when every value is a gap.
bool extremes(const int32_t *ys, size_t n, int32_t none, Extremes &out);

enum class PlaceResult : uint8_t {
    Placed,
    BadInput, // null arrays, too many tags, a tag larger than the area, or a line whose x goes back
    NoRoom,   // no free spot left for a tag
};

// Top-left corners for the n tags inside `area` (in plot coordinates; it
// may reach past the plot, e.g. the chart's padding), placed in order, each
// clear of the tags before it, of every tagged point's dot, of the
// `blocked` rectangles (e.g. a legend or the hold hint) and of every line in
// `lines`.
PlaceResult place(const Tag *tags, size_t n, const Rect &area, const Rect *blocked, size_t blocked_count,
                  const Polyline *lines, size_t line_count, Point *out);

// The free spot nearest `want` (its size is the size to fit) inside `area`,
// clear of `avoid` (kSpacingPx apart) and of every line. Used for the hold
// hint. Same answers as place.
PlaceResult findSpot(const Rect &want, const Rect &area, const Rect *avoid, size_t avoid_count, const Polyline *lines,
                     size_t line_count, Point &out);

// The dot's rectangle for a point.
Rect dotRect(Point anchor);

// True when the rectangles overlap or come closer than `spacing`.
bool overlaps(const Rect &a, const Rect &b, int32_t spacing);

// True when any segment of the line comes within kLineClearPx of r.
bool crossesLine(const Rect &r, const Polyline &line);

} // namespace ChartTags
