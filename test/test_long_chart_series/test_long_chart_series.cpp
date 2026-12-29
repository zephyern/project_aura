// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include <unity.h>

#include <initializer_list>
#include <math.h>
#include <stdlib.h>
#include <time.h>

#include <vector>

#include "ui/ChartPeriod.h"
#include "ui/LongChartSeries.h"

using LongChartSeries::AddResult;
using LongChartSeries::Builder;
using LongChartSeries::Grid;

namespace {

constexpr uint32_t kHour = 3600;
constexpr uint32_t kStart = 1790827200; // a local month start
constexpr int kMetric = ChartsHistory::METRIC_TEMPERATURE;

HistoryAggregate aggregate(double sum, uint32_t count, float low, float high, uint8_t source = 0) {
    HistoryAggregate a;
    a.sum = sum;
    a.count = count;
    a.min = low;
    a.max = high;
    a.min_epoch = kStart;
    a.max_epoch = kStart;
    a.source = source;
    return a;
}

Grid grid(uint32_t slot_seconds, uint32_t count) {
    Grid g;
    g.first_start = kStart;
    g.slot_seconds = slot_seconds;
    g.slot_count = count;
    return g;
}

int add(Builder &b, uint32_t hour, const HistoryAggregate &a) {
    return static_cast<int>(b.add(kStart + hour * kHour, kStart + (hour + 1) * kHour, a));
}

} // namespace

void setUp() {}
void tearDown() {}

void test_slots_covering_rounds_up() {
    TEST_ASSERT_EQUAL_UINT32(248, LongChartSeries::slotsCovering(kStart, kStart + 31 * 24 * kHour, 3 * kHour));
    TEST_ASSERT_EQUAL_UINT32(241, LongChartSeries::slotsCovering(kStart, kStart + 721 * kHour, 3 * kHour));
    TEST_ASSERT_EQUAL_UINT32(0, LongChartSeries::slotsCovering(kStart, kStart, kHour));
    TEST_ASSERT_EQUAL_UINT32(0, LongChartSeries::slotsCovering(kStart, kStart + kHour, 0));
}

void test_slot_middle() {
    const Grid g = grid(3 * kHour, 4);
    TEST_ASSERT_EQUAL_INT64(static_cast<int64_t>(kStart) + 5400, LongChartSeries::slotMiddle(g, 0));
    TEST_ASSERT_EQUAL_INT64(static_cast<int64_t>(kStart) + 3 * 10800 + 5400, LongChartSeries::slotMiddle(g, 3));
}

void test_three_hours_combine_exactly() {
    Builder b;
    TEST_ASSERT_TRUE(b.reset(grid(3 * kHour, 2), false, 0));
    TEST_ASSERT_EQUAL(static_cast<int>(AddResult::Added), add(b, 0, aggregate(10.0 * 12, 12, 9, 11)));
    TEST_ASSERT_EQUAL(static_cast<int>(AddResult::Added), add(b, 1, aggregate(20.0 * 4, 4, 18, 25)));
    TEST_ASSERT_EQUAL(static_cast<int>(AddResult::Added), add(b, 2, aggregate(16.0 * 12, 12, 8, 17)));
    std::vector<ChartPlot::Sample> s;
    b.samples(s);
    TEST_ASSERT_EQUAL_UINT32(2, s.size());
    TEST_ASSERT_TRUE(s[0].valid);
    TEST_ASSERT_TRUE(s[0].has_range);
    // (120 + 80 + 192) / 28 = 14: the sample-weighted mean, not the mean of means.
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, 14.0f, s[0].mean);
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, 8.0f, s[0].low);
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, 25.0f, s[0].high);
    TEST_ASSERT_FALSE(s[1].valid); // no record: a gap
}

void test_records_off_the_grid_are_outside() {
    Builder b;
    TEST_ASSERT_TRUE(b.reset(grid(kHour, 2), false, 0));
    TEST_ASSERT_EQUAL(static_cast<int>(AddResult::Outside),
                      static_cast<int>(b.add(kStart - kHour, kStart, aggregate(1, 1, 1, 1))));
    TEST_ASSERT_EQUAL(static_cast<int>(AddResult::Outside), add(b, 2, aggregate(1, 1, 1, 1)));
    // A record straddling the start counts where its middle is.
    TEST_ASSERT_EQUAL(static_cast<int>(AddResult::Added),
                      static_cast<int>(b.add(kStart - 600, kStart + 1800, aggregate(1, 1, 1, 1))));
}

void test_empty_and_bad_records() {
    Builder b;
    TEST_ASSERT_TRUE(b.reset(grid(kHour, 2), false, 0));
    TEST_ASSERT_EQUAL(static_cast<int>(AddResult::Empty), add(b, 0, HistoryAggregate{}));
    TEST_ASSERT_EQUAL(static_cast<int>(AddResult::BadRecord),
                      static_cast<int>(b.add(kStart + kHour, kStart, aggregate(1, 1, 1, 1))));
}

void test_other_gas_sensor_is_left_out() {
    Builder b;
    TEST_ASSERT_TRUE(b.reset(grid(kHour, 2), true, 5));
    TEST_ASSERT_EQUAL(static_cast<int>(AddResult::WrongSource), add(b, 0, aggregate(1, 1, 1, 1, 1)));
    TEST_ASSERT_EQUAL(static_cast<int>(AddResult::Added), add(b, 1, aggregate(2, 1, 2, 2, 5)));
    std::vector<ChartPlot::Sample> s;
    b.samples(s);
    TEST_ASSERT_FALSE(s[0].valid);
    TEST_ASSERT_TRUE(s[1].valid);
}

namespace {

time_t localNoon(int y, int m, int d) {
    tm t{};
    t.tm_year = y - 1900;
    t.tm_mon = m - 1;
    t.tm_mday = d;
    t.tm_hour = 12;
    t.tm_isdst = -1;
    return mktime(&t);
}

// The rolling Month window ending on y-m-d (ChartPeriod).
ChartPeriod::Window monthWindowEnding(int y, int m, int d) {
    ChartPeriod::Window w;
    TEST_ASSERT_TRUE(ChartPeriod::rollingWindow(ChartPeriod::Rolling::Month, localNoon(y, m, d), 0, w));
    return w;
}

// Local midnight after day `day` (1-based) of the window starting on day key `first_day`.
uint32_t midnightAfterDay(uint32_t first_day, int day) {
    tm local{};
    local.tm_year = static_cast<int>(first_day / 10000U) - 1900;
    local.tm_mon = static_cast<int>((first_day / 100U) % 100U) - 1;
    local.tm_mday = static_cast<int>(first_day % 100U) + day;
    local.tm_isdst = -1;
    return static_cast<uint32_t>(mktime(&local));
}

} // namespace

// The Month layout: a three-hour line over a band of one 24-hour slot per
// local day, both anchored at local midnight on the window's first day.
void test_month_layout_has_three_hour_line_and_one_day_band_slots() {
    TEST_ASSERT_EQUAL_UINT32(3 * kHour, LongChartSeries::kMonthLineSlotSeconds);
    TEST_ASSERT_EQUAL_UINT32(24 * kHour, LongChartSeries::kMonthBandSlotSeconds);
    setenv("TZ", "EST5EDT,M3.2.0,M11.1.0", 1);
    tzset();
    const ChartPeriod::Window w = monthWindowEnding(2026, 12, 28);
    const uint32_t start = w.start;
    const uint32_t end = w.end;
    TEST_ASSERT_EQUAL_UINT32(30 * 24 * kHour, end - start);
    TEST_ASSERT_EQUAL_UINT32(240, LongChartSeries::slotsCovering(start, end, LongChartSeries::kMonthLineSlotSeconds));
    TEST_ASSERT_EQUAL_UINT32(30, LongChartSeries::slotsCovering(start, end, LongChartSeries::kMonthBandSlotSeconds));
}

// Daylight saving days are 23 and 25 hours long, but a daily record goes to
// the slot holding its middle: in a window holding March 8 (spring forward)
// or November 1 (fall back) every local day lands in its own one-day band slot.
void test_month_band_gives_every_local_day_its_own_slot_across_dst() {
    setenv("TZ", "EST5EDT,M3.2.0,M11.1.0", 1);
    tzset();
    // Feb 19 - Mar 20 and Oct 17 - Nov 15, 2026.
    const ChartPeriod::Window windows[] = {monthWindowEnding(2026, 3, 20), monthWindowEnding(2026, 11, 15)};
    const uint32_t days_in_month[] = {30, 30};
    const uint32_t band_slots[] = {30, 31}; // 719 hours; 721 hours (one empty last slot)
    for (size_t m = 0; m < 2; ++m) {
        const uint32_t start = windows[m].start;
        const uint32_t end = windows[m].end;
        const uint32_t slots = LongChartSeries::slotsCovering(start, end, LongChartSeries::kMonthBandSlotSeconds);
        TEST_ASSERT_EQUAL_UINT32(band_slots[m], slots);
        Grid g;
        g.first_start = start;
        g.slot_seconds = LongChartSeries::kMonthBandSlotSeconds;
        g.slot_count = slots;
        Builder b;
        TEST_ASSERT_TRUE(b.reset(g, false, 0));
        uint32_t day_start = start;
        std::vector<uint32_t> day_starts;
        for (uint32_t day = 1; day <= days_in_month[m]; ++day) {
            day_starts.push_back(day_start);
            const uint32_t day_end = midnightAfterDay(windows[m].first_day, static_cast<int>(day));
            TEST_ASSERT_EQUAL(static_cast<int>(AddResult::Added),
                              static_cast<int>(b.add(day_start, day_end, aggregate(day, 1, day, day))));
            day_start = day_end;
        }
        TEST_ASSERT_EQUAL_UINT32(end, day_start);
        std::vector<ChartPlot::Sample> s;
        b.samples(s);
        for (uint32_t day = 1; day <= days_in_month[m]; ++day) {
            TEST_ASSERT_TRUE(s[day - 1].valid);
            TEST_ASSERT_EQUAL_FLOAT(static_cast<float>(day), s[day - 1].low);
            TEST_ASSERT_EQUAL_FLOAT(static_cast<float>(day), s[day - 1].high);
        }
        for (uint32_t slot = days_in_month[m]; slot < slots; ++slot) TEST_ASSERT_FALSE(s[slot].valid);
        // Each slot's span is its local day, midnight to midnight.
        std::vector<LongChartSeries::Span> spans;
        b.spans(spans);
        TEST_ASSERT_EQUAL_UINT32(slots, spans.size());
        for (uint32_t day = 1; day <= days_in_month[m]; ++day) {
            TEST_ASSERT_TRUE(spans[day - 1].valid);
            TEST_ASSERT_EQUAL_UINT32(day_starts[day - 1], spans[day - 1].start);
            const uint32_t next = day < days_in_month[m] ? day_starts[day] : end;
            TEST_ASSERT_EQUAL_UINT32(next, spans[day - 1].end);
        }
        for (uint32_t slot = days_in_month[m]; slot < slots; ++slot) TEST_ASSERT_FALSE(spans[slot].valid);
    }
}

// The step band: two points per day at its span's ends with the same
// low/high; a day without a record is two gap points at the last step's end.
void test_step_band_is_flat_over_each_day() {
    std::vector<ChartPlot::Sample> samples(4);
    std::vector<LongChartSeries::Span> spans(4);
    const uint32_t day = 24 * kHour;
    for (size_t i : {size_t{1}, size_t{3}}) {
        samples[i].valid = true;
        samples[i].has_range = true;
        samples[i].mean = 20.0f;
        samples[i].low = 10.0f + i;
        samples[i].high = 30.0f + i;
        spans[i].valid = true;
        spans[i].start = kStart + i * day;
        spans[i].end = kStart + (i + 1) * day + (i == 1 ? kHour : 0); // a 25-hour day
    }
    ChartPlot::Options options;
    options.point_scale = 10.0f;
    ChartPlot::Stats stats;
    // The line's scale, as plotLine left it.
    stats.has_values = true;
    stats.scale_min = 20.0f;
    stats.scale_max = 20.0f;
    std::vector<ChartBand::Point> band;
    LongChartSeries::plotStepBand(samples.data(), spans.data(), samples.size(), options, band, stats);
    TEST_ASSERT_EQUAL_UINT32(8, band.size());
    // Leading gap at the first step's start, so positions never go back.
    TEST_ASSERT_EQUAL_INT64(kStart + day, band[0].pos);
    TEST_ASSERT_EQUAL_INT64(kStart + day, band[1].pos);
    TEST_ASSERT_EQUAL_INT32(ChartBand::kNoValue, band[0].low);
    TEST_ASSERT_EQUAL_INT64(kStart + day, band[2].pos);
    TEST_ASSERT_EQUAL_INT64(kStart + 2 * day + kHour, band[3].pos);
    TEST_ASSERT_EQUAL_INT32(110, band[2].low);
    TEST_ASSERT_EQUAL_INT32(110, band[3].low);
    TEST_ASSERT_EQUAL_INT32(310, band[2].high);
    TEST_ASSERT_EQUAL_INT32(310, band[3].high);
    // The empty day: no width, where the step before it ended.
    TEST_ASSERT_EQUAL_INT64(kStart + 2 * day + kHour, band[4].pos);
    TEST_ASSERT_EQUAL_INT64(kStart + 2 * day + kHour, band[5].pos);
    TEST_ASSERT_EQUAL_INT32(ChartBand::kNoValue, band[5].high);
    TEST_ASSERT_EQUAL_INT64(kStart + 3 * day, band[6].pos);
    TEST_ASSERT_EQUAL_INT64(kStart + 4 * day, band[7].pos);
    TEST_ASSERT_EQUAL_INT32(130, band[7].low);
    // A long chart's band leaves the scale to the line (BandScale::LineOnly).
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, 20.0f, stats.scale_min);
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, 20.0f, stats.scale_max);
}

namespace {

// A reading every 15 minutes with a strong daily cycle and a slow drift.
float reading(uint32_t epoch) {
    const time_t t = static_cast<time_t>(epoch);
    tm local{};
    localtime_r(&t, &local);
    const double hour = local.tm_hour + local.tm_min / 60.0;
    return static_cast<float>(18.0 + 7.0 * sin((hour - 9.0) * 3.14159265358979 / 12.0) + 0.15 * local.tm_mday);
}

HistoryAggregate readingsBetween(uint32_t start, uint32_t end) {
    HistoryAggregate a;
    for (uint32_t t = start; t < end; t += 900) {
        const float v = reading(t);
        if (a.count == 0 || v < a.min) {
            a.min = v;
            a.min_epoch = t;
        }
        if (a.count == 0 || v > a.max) {
            a.max = v;
            a.max_epoch = t;
        }
        a.sum += v;
        ++a.count;
    }
    return a;
}

struct Rects {
    std::vector<ChartBand::Rect> list;
};

void collectRect(const ChartBand::Rect &rect, void *context) {
    static_cast<Rects *>(context)->list.push_back(rect);
}

} // namespace

// Hourly and daily records made from the same readings, as the device makes
// them: every 3-hour line point lies inside its day's step, both in value and
// in the pixels ChartBand fills, and the band reaches the edges of the chart.
// Sep 21 - Oct 20 has no clock change; in Oct 17 - Nov 15 the grid's 3-hour
// slots run an hour off local midnight after the fall back, so a slot holding hours of two
// days is checked against neither (its mean mixes two days).
void test_month_line_points_sit_inside_their_days_band() {
    setenv("TZ", "EST5EDT,M3.2.0,M11.1.0", 1);
    tzset();
    // Sep 21 - Oct 20 and Oct 17 - Nov 15 (the fall back), 2026.
    for (const ChartPeriod::Window &w : {monthWindowEnding(2026, 10, 20), monthWindowEnding(2026, 11, 15)}) {
        const uint32_t start = w.start;
        const uint32_t end = w.end;
        const uint32_t line_slot = LongChartSeries::kMonthLineSlotSeconds;
        const uint32_t band_slot = LongChartSeries::kMonthBandSlotSeconds;
        const Grid line_grid{start, line_slot, LongChartSeries::slotsCovering(start, end, line_slot)};
        const Grid band_grid{start, band_slot, LongChartSeries::slotsCovering(start, end, band_slot)};
        Builder line;
        Builder band;
        TEST_ASSERT_TRUE(line.reset(line_grid, false, 0));
        TEST_ASSERT_TRUE(band.reset(band_grid, false, 0));
        for (uint32_t t = start; t < end; t += kHour) {
            TEST_ASSERT_EQUAL(static_cast<int>(AddResult::Added),
                              static_cast<int>(line.add(t, t + kHour, readingsBetween(t, t + kHour))));
        }
        uint32_t day_start = start;
        for (int day = 1; day_start < end; ++day) {
            const uint32_t day_end = midnightAfterDay(w.first_day, day);
            TEST_ASSERT_EQUAL(static_cast<int>(AddResult::Added),
                              static_cast<int>(band.add(day_start, day_end, readingsBetween(day_start, day_end))));
            day_start = day_end;
        }
        std::vector<ChartPlot::Sample> line_samples;
        std::vector<ChartPlot::Sample> band_samples;
        std::vector<LongChartSeries::Span> spans;
        line.samples(line_samples);
        band.samples(band_samples);
        band.spans(spans);
        ChartPlot::Options options;
        options.point_scale = 10.0f;
        std::vector<int32_t> values(line_samples.size());
        ChartPlot::Stats stats = ChartPlot::plotLine(line_samples.data(), line_samples.size(), options, values.data());
        std::vector<ChartBand::Point> points;
        LongChartSeries::plotStepBand(band_samples.data(), spans.data(), band_samples.size(), options, points, stats);

        ChartBand::Frame frame;
        frame.x0 = 10;
        frame.width = 700;
        frame.y0 = 5;
        frame.height = 300;
        frame.pos_first = LongChartSeries::slotMiddle(line_grid, 0);
        frame.pos_last = LongChartSeries::slotMiddle(line_grid, line_grid.slot_count - 1);
        frame.value_min = static_cast<int32_t>(floorf(stats.scale_min * options.point_scale));
        frame.value_max = static_cast<int32_t>(ceilf(stats.scale_max * options.point_scale));
        Rects rects;
        TEST_ASSERT_EQUAL(static_cast<int>(ChartBand::Result::Drawn),
                          static_cast<int>(ChartBand::forEachRect(points.data(), points.size(), frame,
                                                                  &collectRect, &rects)));
        int32_t left = INT32_MAX;
        int32_t right = INT32_MIN;
        for (const ChartBand::Rect &r : rects.list) {
            if (r.x1 < left) left = r.x1;
            if (r.x2 > right) right = r.x2;
        }
        TEST_ASSERT_EQUAL_INT32(frame.x0, left);
        // The band runs to the right edge, except where the window's last 3-hour
        // slot is partial (across the fall back, 721 hours): its point sits past
        // midnight at the window's end, and the band stops at that midnight.
        if (static_cast<int64_t>(end) >= frame.pos_last) {
            TEST_ASSERT_EQUAL_INT32(frame.x0 + frame.width, right);
        } else {
            TEST_ASSERT_EQUAL_INT32(ChartBand::xFor(frame, end), right);
        }

        uint32_t checked = 0;
        for (uint32_t i = 0; i < line_grid.slot_count; ++i) {
            const uint32_t slot_start = start + i * line_slot;
            const uint32_t slot_end = slot_start + line_slot;
            size_t day = spans.size();
            for (size_t d = 0; d < spans.size(); ++d) {
                if (spans[d].valid && spans[d].start <= slot_start && slot_end <= spans[d].end) day = d;
            }
            if (day == spans.size()) continue; // the slot holds hours of two days
            TEST_ASSERT_TRUE(line_samples[i].valid);
            TEST_ASSERT_TRUE(points[2 * day].low <= values[i]);
            TEST_ASSERT_TRUE(values[i] <= points[2 * day].high);
            const int32_t x = ChartBand::xFor(frame, LongChartSeries::slotMiddle(line_grid, i));
            const int32_t y = ChartBand::yFor(frame, values[i]);
            bool inside = false;
            for (const ChartBand::Rect &r : rects.list) {
                if (r.x1 <= x && x <= r.x2 && r.y1 <= y && y <= r.y2) inside = true;
            }
            TEST_ASSERT_TRUE_MESSAGE(inside, "a 3-hour line point is outside its day's band");
            ++checked;
        }
        // Without a daylight saving change: all 240 points; across the fall
        // back: all but the slots astride midnight.
        TEST_ASSERT_TRUE(checked >= (w.last_day == 20261020U ? 240U : 200U));
    }
}

QuarterHourRow::SpanRow spanRow(uint32_t start, uint32_t end, const HistoryAggregate &a) {
    QuarterHourRow::SpanRow row;
    row.start_epoch = start;
    row.end_epoch = end;
    row.metrics[kMetric] = a;
    return row;
}

// Month feeds its line and its band from two reads; Year feeds both from one.
void test_feed_hands_records_only_to_the_builders_it_names() {
    Builder line;
    Builder band;
    TEST_ASSERT_TRUE(line.reset(grid(3 * kHour, 8), false, 0));
    TEST_ASSERT_TRUE(band.reset(grid(24 * kHour, 1), false, 0));
    LongChartSeries::Feed line_feed;
    line_feed.line = &line;
    line_feed.metric = kMetric;
    LongChartSeries::Feed band_feed;
    band_feed.band = &band;
    band_feed.metric = kMetric;
    for (uint32_t hour = 0; hour < 24; ++hour) {
        const QuarterHourRow::SpanRow row = spanRow(kStart + hour * kHour, kStart + (hour + 1) * kHour,
                                                    aggregate(20.0 * 12, 12, 20, 20));
        LongChartSeries::feedRecord(row, &line_feed);
    }
    const QuarterHourRow::SpanRow day = spanRow(kStart, kStart + 24 * kHour, aggregate(20.0 * 288, 288, 10, 30));
    LongChartSeries::feedRecord(day, &band_feed);
    std::vector<ChartPlot::Sample> l;
    std::vector<ChartPlot::Sample> d;
    line.samples(l);
    band.samples(d);
    for (const ChartPlot::Sample &s : l) {
        TEST_ASSERT_TRUE(s.valid);
        TEST_ASSERT_EQUAL_FLOAT(20.0f, s.low);
        TEST_ASSERT_EQUAL_FLOAT(20.0f, s.high);
    }
    TEST_ASSERT_EQUAL_FLOAT(10.0f, d[0].low); // the daily record, not the hours
    TEST_ASSERT_EQUAL_FLOAT(30.0f, d[0].high);

    // One read feeding both grids; an invalid record counts once per builder.
    Builder line2;
    Builder band2;
    TEST_ASSERT_TRUE(line2.reset(grid(24 * kHour, 1), false, 0));
    TEST_ASSERT_TRUE(band2.reset(grid(24 * kHour, 1), false, 0));
    LongChartSeries::Feed both;
    both.line = &line2;
    both.band = &band2;
    both.metric = kMetric;
    LongChartSeries::feedRecord(day, &both);
    LongChartSeries::feedRecord(spanRow(kStart + kHour, kStart, aggregate(1, 1, 1, 1)), &both);
    TEST_ASSERT_EQUAL_UINT32(2, both.refused);
    line2.samples(l);
    band2.samples(d);
    TEST_ASSERT_EQUAL_FLOAT(30.0f, l[0].high);
    TEST_ASSERT_EQUAL_FLOAT(30.0f, d[0].high);
    TEST_ASSERT_EQUAL_UINT32(0, line_feed.refused);
    TEST_ASSERT_EQUAL_UINT32(0, band_feed.refused);
}

// The Year view puts each local day (23, 24 or 25 hours) on a 24-hour slot of
// a grid anchored at local midnight on the window's first day: every day of
// a 12-month window with both daylight saving changes lands in its own slot
// (the window ending Dec 31, 2026 starts Jan 1).
void test_year_days_each_get_their_own_day_slot() {
    setenv("TZ", "EST5EDT,M3.2.0,M11.1.0", 1);
    tzset();
    ChartPeriod::Window w;
    TEST_ASSERT_TRUE(ChartPeriod::rollingWindow(ChartPeriod::Rolling::Year, localNoon(2026, 12, 31), 0, w));
    TEST_ASSERT_EQUAL_UINT32(20260101U, w.first_day);
    const uint32_t start = w.start;
    const uint32_t end = w.end;
    constexpr uint32_t kDay = 24 * kHour;
    const uint32_t slots = LongChartSeries::slotsCovering(start, end, kDay);
    TEST_ASSERT_EQUAL_UINT32(365, slots);
    Grid g;
    g.first_start = start;
    g.slot_seconds = kDay;
    g.slot_count = slots;
    Builder b;
    TEST_ASSERT_TRUE(b.reset(g, false, 0));
    uint32_t day_start = start;
    for (uint32_t day = 0; day < slots; ++day) {
        tm local{};
        local.tm_year = 2026 - 1900;
        local.tm_mon = 0;
        local.tm_mday = static_cast<int>(day) + 2; // midnight after this day
        local.tm_isdst = -1;
        const uint32_t day_end = static_cast<uint32_t>(mktime(&local));
        TEST_ASSERT_EQUAL(static_cast<int>(AddResult::Added),
                          static_cast<int>(b.add(day_start, day_end, aggregate(day, 1, day, day))));
        day_start = day_end;
    }
    TEST_ASSERT_EQUAL_UINT32(end, day_start);
    std::vector<ChartPlot::Sample> s;
    b.samples(s);
    TEST_ASSERT_EQUAL_UINT32(slots, s.size());
    for (uint32_t day = 0; day < slots; ++day) {
        TEST_ASSERT_TRUE(s[day].valid);
        TEST_ASSERT_FLOAT_WITHIN(1e-5f, static_cast<float>(day), s[day].mean);
    }
}

void test_reset_rejects_empty_grids() {
    Builder b;
    TEST_ASSERT_FALSE(b.reset(grid(kHour, 0), false, 0));
    TEST_ASSERT_FALSE(b.reset(grid(0, 3), false, 0));
    TEST_ASSERT_EQUAL(static_cast<int>(AddResult::Outside), add(b, 0, aggregate(1, 1, 1, 1)));
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_slots_covering_rounds_up);
    RUN_TEST(test_slot_middle);
    RUN_TEST(test_three_hours_combine_exactly);
    RUN_TEST(test_records_off_the_grid_are_outside);
    RUN_TEST(test_empty_and_bad_records);
    RUN_TEST(test_other_gas_sensor_is_left_out);
    RUN_TEST(test_month_layout_has_three_hour_line_and_one_day_band_slots);
    RUN_TEST(test_month_band_gives_every_local_day_its_own_slot_across_dst);
    RUN_TEST(test_step_band_is_flat_over_each_day);
    RUN_TEST(test_month_line_points_sit_inside_their_days_band);
    RUN_TEST(test_feed_hands_records_only_to_the_builders_it_names);
    RUN_TEST(test_year_days_each_get_their_own_day_slot);
    RUN_TEST(test_reset_rejects_empty_grids);
    return UNITY_END();
}
