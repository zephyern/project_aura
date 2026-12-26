// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include <math.h>
#include <string.h>
#include <unity.h>

#include "ui/ChartTags.h"
#include "ui/ChartValueAxis.h"

using ChartTags::Kind;
using ChartTags::Point;
using ChartTags::Rect;
using ChartTags::Tag;

void setUp() {}
void tearDown() {}

namespace {

constexpr int32_t kPlotW = 718;
constexpr int32_t kPlotH = 172;
constexpr int32_t kTagW = 110;
constexpr int32_t kTagH = 22;
constexpr int32_t kNone = INT32_MAX;
// The plot alone, and the plot with the chart's padding around it (the
// firmware's placement area; 12 px as the chart's style, our test value).
constexpr int32_t kPadPx = 12;
constexpr Rect kPlot{0, 0, kPlotW, kPlotH};
constexpr Rect kPadded{-kPadPx, -kPadPx, kPlotW + 2 * kPadPx, kPlotH + 2 * kPadPx};

ChartValueAxis::Limits limits(float point_scale) {
    ChartValueAxis::Limits l;
    l.point_scale = point_scale;
    return l;
}

Rect rectAt(const Point &p, const Tag &t) {
    return Rect{p.x, p.y, t.w, t.h};
}

void assertIn(const Point &p, const Tag &t, const Rect &area) {
    TEST_ASSERT_TRUE(p.x >= area.x && p.y >= area.y);
    TEST_ASSERT_TRUE(p.x + t.w <= area.x + area.w && p.y + t.h <= area.y + area.h);
}

void assertInside(const Point &p, const Tag &t) {
    assertIn(p, t, kPlot);
}

bool placed(const Tag *tags, size_t n, const Rect *blocked, size_t blocked_count, Point *out) {
    return ChartTags::place(tags, n, kPlot, blocked, blocked_count, nullptr, 0, out) ==
           ChartTags::PlaceResult::Placed;
}

void assertApart(const Point *out, const Tag *tags, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        for (size_t j = i + 1; j < n; ++j) {
            TEST_ASSERT_FALSE(ChartTags::overlaps(rectAt(out[i], tags[i]), rectAt(out[j], tags[j]), 0));
        }
    }
}

} // namespace

// --- the value axis -------------------------------------------------------

void test_temperature_day_gets_one_degree_steps() {
    // The sketch's day: 19.7 to 22.3 C -> 19, 20, 21, 22, 23.
    ChartValueAxis::Range r;
    TEST_ASSERT_TRUE(ChartValueAxis::fit(19.7f, 22.3f, limits(10.0f), r));
    TEST_ASSERT_EQUAL_FLOAT(19.0f, r.axis.min);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, r.axis.step);
    TEST_ASSERT_EQUAL_FLOAT(23.0f, ChartValueAxis::labelValue(r.axis, ChartValueAxis::kLabels - 1));
    TEST_ASSERT_EQUAL_INT32(190, r.coord_min);
    TEST_ASSERT_EQUAL_INT32(230, r.coord_max);
    TEST_ASSERT_EQUAL_UINT8(5, ChartValueAxis::kLabels);
}

void test_co2_range_gets_round_hundreds() {
    // 405..1210 ppm: steps of 200 would end at 1200, so 500 (as MultiChartAxis).
    ChartValueAxis::Range r;
    ChartValueAxis::Limits l = limits(1.0f);
    l.floor_zero = true;
    TEST_ASSERT_TRUE(ChartValueAxis::fit(405.0f, 1210.0f, l, r));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, r.axis.min);
    TEST_ASSERT_EQUAL_FLOAT(500.0f, r.axis.step);
    TEST_ASSERT_EQUAL_INT32(2000, r.coord_max);
}

void test_flat_line_widens_to_four_stored_steps() {
    // A flat 21.0 C line (stored in tenths): four tenths around it,
    // 20.8..21.2 in 0.1s.
    ChartValueAxis::Range r;
    TEST_ASSERT_TRUE(ChartValueAxis::fit(21.0f, 21.0f, limits(10.0f), r));
    TEST_ASSERT_EQUAL_INT32(208, r.coord_min);
    TEST_ASSERT_EQUAL_INT32(212, r.coord_max);
    TEST_ASSERT_EQUAL_FLOAT(0.1f, r.axis.step);
    TEST_ASSERT_EQUAL_UINT8(1, r.axis.decimals);
    // A flat 420 ppm CO2 line (whole ppm): 418..422 in 1s.
    TEST_ASSERT_TRUE(ChartValueAxis::fit(420.0f, 420.0f, limits(1.0f), r));
    TEST_ASSERT_EQUAL_FLOAT(418.0f, r.axis.min);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, r.axis.step);
    // A flat 29.91 inHg line (hundredths): 29.89..29.93 in 0.01s.
    TEST_ASSERT_TRUE(ChartValueAxis::fit(29.91f, 29.91f, limits(100.0f), r));
    TEST_ASSERT_EQUAL_INT32(2989, r.coord_min);
    TEST_ASSERT_EQUAL_INT32(2993, r.coord_max);
    TEST_ASSERT_EQUAL_UINT8(2, r.axis.decimals);
    // Readings two steps apart (PM0.5 2..3 #/cm3): 1..5, the line in the middle.
    TEST_ASSERT_TRUE(ChartValueAxis::fit(2.0f, 3.0f, limits(1.0f), r));
    TEST_ASSERT_EQUAL_INT32(1, r.coord_min);
    TEST_ASSERT_EQUAL_INT32(5, r.coord_max);
}

void test_low_readings_fill_the_axis() {
    // Daniel's PM0.5 3h chart, Dec 25, 2026: readings 1..4 #/cm3 showed on a
    // 0..200 axis (the author's 200 minimum span). Now 1..5 in 1s.
    ChartValueAxis::Range r;
    ChartValueAxis::Limits l = limits(1.0f);
    l.floor_zero = true;
    TEST_ASSERT_TRUE(ChartValueAxis::fit(1.0f, 4.0f, l, r));
    TEST_ASSERT_EQUAL_FLOAT(1.0f, r.axis.min);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, r.axis.step);
    TEST_ASSERT_EQUAL_INT32(5, r.coord_max);
    // HCHO 3..7 ppb (the author's 40 minimum span): 3..7.
    TEST_ASSERT_TRUE(ChartValueAxis::fit(3.0f, 7.0f, l, r));
    TEST_ASSERT_EQUAL_FLOAT(3.0f, r.axis.min);
    TEST_ASSERT_EQUAL_FLOAT(7.0f, r.axis.max());
    // CO 0..0.3 ppm in tenths (the author's 5 minimum span): 0..0.4 in 0.1s.
    l.point_scale = 10.0f;
    TEST_ASSERT_TRUE(ChartValueAxis::fit(0.0f, 0.3f, l, r));
    TEST_ASSERT_EQUAL_INT32(0, r.coord_min);
    TEST_ASSERT_EQUAL_INT32(4, r.coord_max);
    // Pressure 1013.2..1013.6 hPa in tenths (the author's 2 hPa minimum span).
    TEST_ASSERT_TRUE(ChartValueAxis::fit(1013.2f, 1013.6f, limits(10.0f), r));
    TEST_ASSERT_EQUAL_INT32(10132, r.coord_min);
    TEST_ASSERT_EQUAL_INT32(10136, r.coord_max);
}

void test_floor_zero_moves_the_span_up() {
    // A flat 0 #/cm3 PM0.5 line widens upward from zero: 0..4.
    ChartValueAxis::Range r;
    ChartValueAxis::Limits l = limits(1.0f);
    l.floor_zero = true;
    TEST_ASSERT_TRUE(ChartValueAxis::fit(0.0f, 0.0f, l, r));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, r.axis.min);
    TEST_ASSERT_EQUAL_FLOAT(4.0f, r.axis.max());
}

void test_ceiling_keeps_humidity_at_or_under_100() {
    ChartValueAxis::Range r;
    ChartValueAxis::Limits l = limits(10.0f);
    l.floor_zero = true;
    l.has_ceiling = true;
    l.ceiling = 100.0f;
    TEST_ASSERT_TRUE(ChartValueAxis::fit(42.0f, 98.0f, l, r));
    TEST_ASSERT_EQUAL_FLOAT(100.0f, r.axis.max());
    TEST_ASSERT_TRUE(r.axis.min <= 42.0f);
    // 96..100: 96..100 in 1s, not past 100.
    TEST_ASSERT_TRUE(ChartValueAxis::fit(96.0f, 100.0f, l, r));
    TEST_ASSERT_EQUAL_FLOAT(100.0f, r.axis.max());
    TEST_ASSERT_EQUAL_FLOAT(96.0f, r.axis.min);
    // A flat 100 % line widens down from the ceiling: 99.6..100.
    TEST_ASSERT_TRUE(ChartValueAxis::fit(100.0f, 100.0f, l, r));
    TEST_ASSERT_EQUAL_INT32(996, r.coord_min);
    TEST_ASSERT_EQUAL_INT32(1000, r.coord_max);
}

void test_axis_refuses_bad_input() {
    ChartValueAxis::Range r;
    TEST_ASSERT_FALSE(ChartValueAxis::fit(NAN, 1.0f, limits(1.0f), r));
    TEST_ASSERT_FALSE(ChartValueAxis::fit(2.0f, 1.0f, limits(1.0f), r));
    TEST_ASSERT_FALSE(ChartValueAxis::fit(1.0f, 2.0f, limits(0.0f), r));
}

void test_labels_print_the_value_and_unit() {
    char buf[16];
    TEST_ASSERT_TRUE(ChartValueAxis::formatLabel(21.0f, 0, "C", buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("21C", buf);
    TEST_ASSERT_TRUE(ChartValueAxis::formatLabel(-0.0f, 1, "%", buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("0.0%", buf);
    TEST_ASSERT_FALSE(ChartValueAxis::formatLabel(12345.0f, 0, "ppm", buf, 4));
}

void test_margin_is_40_px_or_the_widest_label() {
    TEST_ASSERT_EQUAL_INT32(40, ChartValueAxis::marginFor(20));
    TEST_ASSERT_EQUAL_INT32(64, ChartValueAxis::marginFor(60));
}

// --- the tags -------------------------------------------------------------

void test_extremes_skip_gaps() {
    const int32_t ys[] = {kNone, 205, 230, kNone, 190, 230, 198, kNone};
    ChartTags::Extremes e;
    TEST_ASSERT_TRUE(ChartTags::extremes(ys, 8, kNone, e));
    TEST_ASSERT_EQUAL_UINT32(2, e.max_index);  // first of the two highs
    TEST_ASSERT_EQUAL_UINT32(4, e.min_index);
    TEST_ASSERT_EQUAL_UINT32(6, e.last_index); // last drawn, not last slot
    const int32_t gaps[] = {kNone, kNone};
    TEST_ASSERT_FALSE(ChartTags::extremes(gaps, 2, kNone, e));
}

void test_tags_sit_next_to_their_points() {
    const Tag tags[] = {
        {Kind::Max, {360, 40}, kTagW, kTagH},
        {Kind::Min, {150, 130}, kTagW, kTagH},
        {Kind::Now, {717, 90}, kTagW, kTagH},
    };
    Point out[3];
    TEST_ASSERT_TRUE(placed(tags, 3, nullptr, 0, out));
    // MAX centred just above its point.
    TEST_ASSERT_EQUAL_INT32(360 - kTagW / 2, out[0].x);
    TEST_ASSERT_EQUAL_INT32(40 - ChartTags::kGapPx - kTagH, out[0].y);
    // MIN centred just below.
    TEST_ASSERT_EQUAL_INT32(150 - kTagW / 2, out[1].x);
    TEST_ASSERT_EQUAL_INT32(130 + ChartTags::kGapPx, out[1].y);
    // NOW up and to the left of the last point, off the line coming in.
    TEST_ASSERT_EQUAL_INT32(717 - ChartTags::kGapPx - kTagW, out[2].x);
    TEST_ASSERT_EQUAL_INT32(90 - ChartTags::kGapPx - kTagH, out[2].y);
}

void test_tags_slide_inside_at_the_edges() {
    // MAX at the left edge, MIN at the right edge: slid in sideways.
    const Tag tags[] = {
        {Kind::Max, {0, 60}, kTagW, kTagH},
        {Kind::Min, {kPlotW - 1, 100}, kTagW, kTagH},
    };
    Point out[2];
    TEST_ASSERT_TRUE(placed(tags, 2, nullptr, 0, out));
    TEST_ASSERT_EQUAL_INT32(0, out[0].x);
    TEST_ASSERT_EQUAL_INT32(60 - ChartTags::kGapPx - kTagH, out[0].y);
    TEST_ASSERT_EQUAL_INT32(kPlotW - kTagW, out[1].x);
    TEST_ASSERT_EQUAL_INT32(100 + ChartTags::kGapPx, out[1].y);
}

void test_tags_at_the_top_and_bottom_move_off_their_dots() {
    // MAX on the top line has no room above, MIN on the bottom none below:
    // each goes to the nearest spot next to its point that is off its dot.
    const Tag tags[] = {
        {Kind::Max, {300, 0}, kTagW, kTagH},
        {Kind::Min, {500, kPlotH - 1}, kTagW, kTagH},
    };
    Point out[2];
    TEST_ASSERT_TRUE(placed(tags, 2, nullptr, 0, out));
    for (size_t i = 0; i < 2; ++i) {
        assertInside(out[i], tags[i]);
        for (size_t d = 0; d < 2; ++d) {
            TEST_ASSERT_FALSE(ChartTags::overlaps(rectAt(out[i], tags[i]), ChartTags::dotRect(tags[d].anchor), 0));
        }
    }
}

void test_max_at_now_does_not_overlap() {
    // The newest point is also the highest: both tags, apart, neither on a dot.
    const Tag tags[] = {
        {Kind::Max, {717, 20}, kTagW, kTagH},
        {Kind::Min, {10, 150}, kTagW, kTagH},
        {Kind::Now, {717, 20}, kTagW, kTagH},
    };
    Point out[3];
    TEST_ASSERT_TRUE(placed(tags, 3, nullptr, 0, out));
    assertApart(out, tags, 3);
    for (size_t i = 0; i < 3; ++i) {
        assertInside(out[i], tags[i]);
        for (size_t d = 0; d < 3; ++d) {
            TEST_ASSERT_FALSE(ChartTags::overlaps(rectAt(out[i], tags[i]), ChartTags::dotRect(tags[d].anchor), 0));
        }
    }
}

void test_blocked_areas_are_kept_clear() {
    // A legend in the bottom-right corner, right where NOW would go.
    const Rect legend{kPlotW - 200, kPlotH - 30, 200, 30};
    const Tag tags[] = {{Kind::Now, {717, 155}, kTagW, kTagH}};
    Point out[1];
    TEST_ASSERT_TRUE(placed(tags, 1, &legend, 1, out));
    TEST_ASSERT_FALSE(ChartTags::overlaps(rectAt(out[0], tags[0]), legend, 0));
}

void test_six_tags_never_overlap() {
    // Two lines, every point crowded together in many spots across the plot.
    for (int32_t step = 0; step < 40; ++step) {
        const int32_t x = (step * 37) % kPlotW;
        const int32_t y = (step * 53) % kPlotH;
        const Tag tags[] = {
            {Kind::Max, {x, y}, kTagW, kTagH},          {Kind::Min, {x, (y + 9) % kPlotH}, kTagW, kTagH},
            {Kind::Now, {kPlotW - 1, y}, kTagW, kTagH}, {Kind::Max, {x + 3, y}, kTagW, kTagH},
            {Kind::Min, {x, (y + 4) % kPlotH}, kTagW, kTagH}, {Kind::Now, {kPlotW - 1, (y + 5) % kPlotH}, kTagW, kTagH},
        };
        Point out[6];
        TEST_ASSERT_TRUE(placed(tags, 6, nullptr, 0, out));
        assertApart(out, tags, 6);
        for (size_t i = 0; i < 6; ++i) assertInside(out[i], tags[i]);
    }
}

void test_place_refuses_what_cannot_fit() {
    const Tag huge[] = {{Kind::Max, {10, 10}, kPlotW + 1, kTagH}};
    Point out[ChartTags::kMaxTags + 1];
    using ChartTags::PlaceResult;
    TEST_ASSERT_TRUE(PlaceResult::BadInput == ChartTags::place(huge, 1, kPlot, nullptr, 0, nullptr, 0, out));
    Tag many[ChartTags::kMaxTags + 1];
    TEST_ASSERT_TRUE(PlaceResult::BadInput ==
                     ChartTags::place(many, ChartTags::kMaxTags + 1, kPlot, nullptr, 0, nullptr, 0, out));
    // A line whose x goes back is not a chart line.
    const Point back[] = {{10, 10}, {5, 10}};
    const ChartTags::Polyline bad{back, 2};
    const Tag one[] = {{Kind::Max, {10, 100}, kTagW, kTagH}};
    TEST_ASSERT_TRUE(PlaceResult::BadInput == ChartTags::place(one, 1, kPlot, nullptr, 0, &bad, 1, out));
    // A plot with room for one tag only.
    const Tag two[] = {{Kind::Max, {5, 5}, 50, 20}, {Kind::Min, {5, 5}, 50, 20}};
    TEST_ASSERT_TRUE(PlaceResult::NoRoom == ChartTags::place(two, 2, Rect{0, 0, 60, 24}, nullptr, 0, nullptr, 0, out));
}

// --- the axis fits the data, and tags clear of the lines -------------------

namespace {

// Lines kept this far from the top and bottom grid lines leave a tag and its
// gap room on its side of its point (22 + 8 + 2 px).
constexpr int32_t kInsetPx = kTagH + ChartTags::kGapPx + 2;

// Independent of ChartTags::crossesLine: every drawn point, and every
// quarter pixel along each segment, stays outside the tag grown by
// kLineClearPx.
bool touchesLine(const Rect &r, const ChartTags::Polyline &line) {
    const float x0 = static_cast<float>(r.x - ChartTags::kLineClearPx);
    const float y0 = static_cast<float>(r.y - ChartTags::kLineClearPx);
    const float x1 = static_cast<float>(r.x + r.w - 1 + ChartTags::kLineClearPx);
    const float y1 = static_cast<float>(r.y + r.h - 1 + ChartTags::kLineClearPx);
    for (size_t i = 0; i < line.count; ++i) {
        const Point &p = line.points[i];
        if (p.y == ChartTags::kNoPoint) continue;
        const bool next = i + 1 < line.count && line.points[i + 1].y != ChartTags::kNoPoint;
        const Point &q = next ? line.points[i + 1] : p;
        const float len = fabsf(static_cast<float>(q.x - p.x)) + fabsf(static_cast<float>(q.y - p.y));
        const int steps = static_cast<int>(len * 4.0f) + 1;
        for (int s = 0; s <= steps; ++s) {
            const float t = static_cast<float>(s) / static_cast<float>(steps);
            const float x = static_cast<float>(p.x) + t * static_cast<float>(q.x - p.x);
            const float y = static_cast<float>(p.y) + t * static_cast<float>(q.y - p.y);
            if (x >= x0 && x <= x1 && y >= y0 && y <= y1) return true;
        }
    }
    return false;
}

struct Lcg {
    uint32_t state;
    float next() {
        state = state * 1664525u + 1013904223u;
        return static_cast<float>(state >> 8) / static_cast<float>(1u << 24);
    }
};

constexpr size_t kLinePoints = 145;
constexpr int32_t kNoValue = INT32_MIN;

// One made-up line of shape `shape`, its values (kNoValue for a gap) and its
// points in a plot whose values run from y top_px (highest) to y bottom_px.
void makeLine(int shape, Lcg &rng, int32_t top_px, int32_t bottom_px, int32_t *values, Point *points) {
    float v[kLinePoints];
    const float phase = rng.next() * 6.283f;
    const float waves = 0.5f + rng.next() * 3.0f;
    const size_t spike = static_cast<size_t>(rng.next() * (kLinePoints - 1));
    float walk = 0.5f;
    for (size_t i = 0; i < kLinePoints; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kLinePoints - 1);
        switch (shape % 6) {
            case 0: v[i] = sinf(phase + t * waves * 6.283f); break;                   // smooth day
            case 1: walk += (rng.next() - 0.5f) * 0.2f; v[i] = walk; break;           // noisy
            case 2: v[i] = (i / 24) % 2 ? 1.0f : 0.0f; break;                         // steps
            case 3: v[i] = i == spike ? 1.0f : rng.next() * 0.1f; break;              // one spike
            case 4: v[i] = t; break;                                                  // rising to NOW
            default: v[i] = 1.0f - t * t; break;                                      // falling to NOW
        }
    }
    float lo = v[0], hi = v[0];
    for (size_t i = 1; i < kLinePoints; ++i) {
        if (v[i] < lo) lo = v[i];
        if (v[i] > hi) hi = v[i];
    }
    const bool gaps = shape % 4 == 1;
    for (size_t i = 0; i < kLinePoints; ++i) {
        const int32_t x = static_cast<int32_t>((static_cast<int64_t>(kPlotW - 1) * i) / (kLinePoints - 1));
        const bool gap = gaps && i > 10 && i < kLinePoints - 1 && (i / 7) % 5 == 0;
        if (gap) {
            values[i] = kNoValue;
            points[i] = Point{x, ChartTags::kNoPoint};
            continue;
        }
        const float u = hi > lo ? (v[i] - lo) / (hi - lo) : 0.5f;
        values[i] = static_cast<int32_t>(u * 100000.0f);
        points[i] = Point{x, bottom_px - static_cast<int32_t>(lroundf(u * static_cast<float>(bottom_px - top_px)))};
    }
}

// Places the tags of the first `lines` lines and returns ChartTags::place's
// answer; when placed, checks every tag against every line, the area, the
// dots and the other tags.
ChartTags::PlaceResult placeOnLines(const int32_t (*values)[kLinePoints], const Point (*points)[kLinePoints],
                                    size_t lines, Tag *tags, Point *out, const Rect &area = kPadded) {
    ChartTags::Polyline polys[2];
    size_t n = 0;
    for (size_t l = 0; l < lines; ++l) {
        polys[l] = ChartTags::Polyline{points[l], kLinePoints};
        ChartTags::Extremes e;
        TEST_ASSERT_TRUE(ChartTags::extremes(values[l], kLinePoints, kNoValue, e));
        tags[n++] = Tag{Kind::Max, points[l][e.max_index], kTagW, kTagH};
        tags[n++] = Tag{Kind::Min, points[l][e.min_index], kTagW, kTagH};
        tags[n++] = Tag{Kind::Now, points[l][e.last_index], kTagW + 10, kTagH};
    }
    const ChartTags::PlaceResult result = ChartTags::place(tags, n, area, nullptr, 0, polys, lines, out);
    if (result != ChartTags::PlaceResult::Placed) return result;
    assertApart(out, tags, n);
    for (size_t i = 0; i < n; ++i) {
        assertIn(out[i], tags[i], area);
        const Rect r = rectAt(out[i], tags[i]);
        for (size_t l = 0; l < lines; ++l) {
            TEST_ASSERT_FALSE(touchesLine(r, polys[l]));
            TEST_ASSERT_FALSE(ChartTags::crossesLine(r, polys[l]));
        }
        for (size_t d = 0; d < n; ++d) {
            TEST_ASSERT_FALSE(ChartTags::overlaps(r, ChartTags::dotRect(tags[d].anchor), 0));
        }
    }
    return result;
}

} // namespace

void test_axis_fits_the_data_alone() {
    // Daniel, Dec 24, 2026: "Keep the scale so it shows the data as much as
    // possible." The 24h picture's day, 19.9..22.4 C: 19..23 in 1s, not the
    // 18..26 the tags once widened it to.
    ChartValueAxis::Range r;
    TEST_ASSERT_TRUE(ChartValueAxis::fit(19.9f, 22.4f, limits(10.0f), r));
    TEST_ASSERT_EQUAL_FLOAT(19.0f, r.axis.min);
    TEST_ASSERT_EQUAL_FLOAT(23.0f, r.axis.max());
    // The Month picture's 19.7..23.3 C: 18..26 in 2s, not 15..35.
    TEST_ASSERT_TRUE(ChartValueAxis::fit(19.7f, 23.3f, limits(10.0f), r));
    TEST_ASSERT_EQUAL_FLOAT(18.0f, r.axis.min);
    TEST_ASSERT_EQUAL_FLOAT(26.0f, r.axis.max());
}

void test_tags_never_change_the_axis() {
    // Lines filling the whole fitted axis, top grid line to bottom: the tags
    // are placed (in the padding if need be) and the axis fitted to the same
    // values comes out identical, with and without tags placed.
    struct Case {
        float low, high, scale;
    };
    const Case cases[] = {{19.9f, 22.4f, 10.0f}, {19.7f, 23.3f, 10.0f}, {405.0f, 1210.0f, 1.0f}};
    Lcg rng{4242u};
    int32_t values[2][kLinePoints];
    Point points[2][kLinePoints];
    Tag tags[ChartTags::kMaxTags];
    Point out[ChartTags::kMaxTags];
    for (const Case &c : cases) {
        ChartValueAxis::Range without;
        TEST_ASSERT_TRUE(ChartValueAxis::fit(c.low, c.high, limits(c.scale), without));
        const float span = without.axis.max() - without.axis.min;
        const int32_t top = static_cast<int32_t>(lroundf((without.axis.max() - c.high) / span * (kPlotH - 1)));
        const int32_t bottom = static_cast<int32_t>(lroundf((without.axis.max() - c.low) / span * (kPlotH - 1)));
        for (int shape = 0; shape < 6; ++shape) {
            makeLine(shape, rng, top, bottom, values[0], points[0]);
            TEST_ASSERT_TRUE(placeOnLines(values, points, 1, tags, out) == ChartTags::PlaceResult::Placed);
            ChartValueAxis::Range with;
            TEST_ASSERT_TRUE(ChartValueAxis::fit(c.low, c.high, limits(c.scale), with));
            TEST_ASSERT_EQUAL_FLOAT(without.axis.min, with.axis.min);
            TEST_ASSERT_EQUAL_FLOAT(without.axis.step, with.axis.step);
            TEST_ASSERT_EQUAL_INT32(without.coord_min, with.coord_min);
            TEST_ASSERT_EQUAL_INT32(without.coord_max, with.coord_max);
        }
    }
}

void test_max_near_the_top_goes_into_the_padding() {
    // A spike 20 px under the top grid line: MAX keeps above its point,
    // reaching past the grid into the chart's padding.
    Point spike[kLinePoints];
    for (size_t i = 0; i < kLinePoints; ++i) {
        const int32_t x = static_cast<int32_t>((static_cast<int64_t>(kPlotW - 1) * i) / (kLinePoints - 1));
        spike[i] = Point{x, i == kLinePoints / 2 ? 20 : kPlotH - 20};
    }
    const ChartTags::Polyline line{spike, kLinePoints};
    const Tag tags[] = {{Kind::Max, spike[kLinePoints / 2], kTagW, kTagH}};
    Point out[1];
    TEST_ASSERT_TRUE(ChartTags::place(tags, 1, kPadded, nullptr, 0, &line, 1, out) == ChartTags::PlaceResult::Placed);
    TEST_ASSERT_EQUAL_INT32(20 - ChartTags::kGapPx - kTagH, out[0].y);
    TEST_ASSERT_TRUE(out[0].y < 0);
    assertIn(out[0], tags[0], kPadded);
    TEST_ASSERT_FALSE(touchesLine(Rect{out[0].x, out[0].y, kTagW, kTagH}, line));
}

void test_line_crossing_is_found_between_points() {
    // A steep segment through the tag with both ends outside it.
    const Point steep[] = {{100, 0}, {110, 171}};
    const ChartTags::Polyline line{steep, 2};
    TEST_ASSERT_TRUE(ChartTags::crossesLine(Rect{95, 80, 20, 10}, line));
    // Over the tag's rows (77..92 with the clearance) the segment runs at
    // x 104.5..105.4. A tag whose right column is 100 stays clear by more
    // than kLineClearPx (3); one ending at 102 comes within it.
    TEST_ASSERT_FALSE(ChartTags::crossesLine(Rect{60, 80, 41, 10}, line));
    TEST_ASSERT_TRUE(ChartTags::crossesLine(Rect{60, 80, 43, 10}, line));
    // A gap breaks the line: nothing is drawn between the two points around it.
    const Point gapped[] = {{0, 50}, {100, ChartTags::kNoPoint}, {200, 50}};
    const ChartTags::Polyline broken{gapped, 3};
    TEST_ASSERT_FALSE(ChartTags::crossesLine(Rect{90, 45, 20, 10}, broken));
    // A lone drawn point is still a point.
    const Point lone[] = {{0, ChartTags::kNoPoint}, {100, 50}, {200, ChartTags::kNoPoint}};
    const ChartTags::Polyline dot{lone, 3};
    TEST_ASSERT_TRUE(ChartTags::crossesLine(Rect{90, 45, 20, 10}, dot));
}

void test_tags_never_cross_a_line() {
    // One and two lines of many shapes, kept off the grid's edges and running
    // to its very edges (as the axis fitted to the data gives): no tag touches
    // a line.
    Lcg rng{12345u};
    int32_t values[2][kLinePoints];
    Point points[2][kLinePoints];
    Tag tags[ChartTags::kMaxTags];
    Point out[ChartTags::kMaxTags];
    size_t placed_count = 0;
    for (int round = 0; round < 120; ++round) {
        const bool inset = round % 3 != 2;
        const int32_t top = inset ? kInsetPx : 0;
        const int32_t bottom = inset ? kPlotH - 1 - kInsetPx : kPlotH - 1;
        const size_t lines = round % 2 ? 2 : 1;
        for (size_t l = 0; l < lines; ++l) {
            // Two lines share the axis: the second runs in a part of it.
            const int32_t span = bottom - top;
            const int32_t t2 = l == 0 ? top : top + static_cast<int32_t>(rng.next() * span / 2);
            const int32_t b2 = l == 0 ? bottom : bottom - static_cast<int32_t>(rng.next() * span / 3);
            makeLine(round + static_cast<int>(l) * 3, rng, t2, b2 > t2 ? b2 : t2, values[l], points[l]);
        }
        const ChartTags::PlaceResult result = placeOnLines(values, points, lines, tags, out);
        // A single line's tags always find a spot.
        if (lines == 1) TEST_ASSERT_TRUE(result == ChartTags::PlaceResult::Placed);
        if (result == ChartTags::PlaceResult::Placed) ++placed_count;
    }
    TEST_ASSERT_TRUE(placed_count >= 80);
}

void test_max_above_and_min_below_when_inset() {
    Lcg rng{777u};
    int32_t values[2][kLinePoints];
    Point points[2][kLinePoints];
    Tag tags[ChartTags::kMaxTags];
    Point out[ChartTags::kMaxTags];
    for (int round = 0; round < 60; ++round) {
        makeLine(round, rng, kInsetPx, kPlotH - 1 - kInsetPx, values[0], points[0]);
        TEST_ASSERT_TRUE(placeOnLines(values, points, 1, tags, out) == ChartTags::PlaceResult::Placed);
        // MAX: its bottom a clear gap above its point. MIN: its top below.
        TEST_ASSERT_TRUE(out[0].y + tags[0].h <= tags[0].anchor.y - ChartTags::kGapPx);
        TEST_ASSERT_TRUE(out[1].y >= tags[1].anchor.y + ChartTags::kGapPx);
    }
}

void test_hint_spot_is_clear_of_tags_and_lines() {
    // A line straight across the top middle, MAX and NOW tags up there too.
    Point flat[kLinePoints];
    for (size_t i = 0; i < kLinePoints; ++i) {
        flat[i] = Point{static_cast<int32_t>((static_cast<int64_t>(kPlotW - 1) * i) / (kLinePoints - 1)), 20};
    }
    const ChartTags::Polyline line{flat, kLinePoints};
    const Rect taken[] = {{300, 30, kTagW, kTagH}, {560, 30, kTagW, kTagH}};
    const Rect want{(kPlotW - 180) / 2, 6, 180, kTagH};
    Point at;
    TEST_ASSERT_TRUE(ChartTags::findSpot(want, kPlot, taken, 2, &line, 1, at) ==
                     ChartTags::PlaceResult::Placed);
    const Rect hint{at.x, at.y, want.w, want.h};
    TEST_ASSERT_FALSE(touchesLine(hint, line));
    for (const Rect &t : taken) TEST_ASSERT_FALSE(ChartTags::overlaps(hint, t, ChartTags::kSpacingPx));
    TEST_ASSERT_TRUE(at.x >= 0 && at.y >= 0 && at.x + want.w <= kPlotW && at.y + want.h <= kPlotH);
    // A free top middle is used as asked.
    TEST_ASSERT_TRUE(ChartTags::findSpot(want, kPlot, nullptr, 0, nullptr, 0, at) ==
                     ChartTags::PlaceResult::Placed);
    TEST_ASSERT_EQUAL_INT32(want.x, at.x);
    TEST_ASSERT_EQUAL_INT32(want.y, at.y);
    // Too big for the plot, or a plot fully taken.
    const Rect huge{0, 0, kPlotW + 1, 10};
    TEST_ASSERT_TRUE(ChartTags::findSpot(huge, kPlot, nullptr, 0, nullptr, 0, at) ==
                     ChartTags::PlaceResult::BadInput);
    const Rect all{0, 0, kPlotW, kPlotH};
    TEST_ASSERT_TRUE(ChartTags::findSpot(want, kPlot, &all, 1, nullptr, 0, at) ==
                     ChartTags::PlaceResult::NoRoom);
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_temperature_day_gets_one_degree_steps);
    RUN_TEST(test_co2_range_gets_round_hundreds);
    RUN_TEST(test_flat_line_widens_to_four_stored_steps);
    RUN_TEST(test_low_readings_fill_the_axis);
    RUN_TEST(test_floor_zero_moves_the_span_up);
    RUN_TEST(test_ceiling_keeps_humidity_at_or_under_100);
    RUN_TEST(test_axis_refuses_bad_input);
    RUN_TEST(test_labels_print_the_value_and_unit);
    RUN_TEST(test_margin_is_40_px_or_the_widest_label);
    RUN_TEST(test_extremes_skip_gaps);
    RUN_TEST(test_tags_sit_next_to_their_points);
    RUN_TEST(test_tags_slide_inside_at_the_edges);
    RUN_TEST(test_tags_at_the_top_and_bottom_move_off_their_dots);
    RUN_TEST(test_max_at_now_does_not_overlap);
    RUN_TEST(test_blocked_areas_are_kept_clear);
    RUN_TEST(test_six_tags_never_overlap);
    RUN_TEST(test_place_refuses_what_cannot_fit);
    RUN_TEST(test_axis_fits_the_data_alone);
    RUN_TEST(test_tags_never_change_the_axis);
    RUN_TEST(test_max_near_the_top_goes_into_the_padding);
    RUN_TEST(test_line_crossing_is_found_between_points);
    RUN_TEST(test_tags_never_cross_a_line);
    RUN_TEST(test_max_above_and_min_below_when_inset);
    RUN_TEST(test_hint_spot_is_clear_of_tags_and_lines);
    return UNITY_END();
}
