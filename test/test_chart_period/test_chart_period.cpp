// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include <unity.h>

#include <initializer_list>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "ui/ChartPeriod.h"

using ChartPeriod::Navigator;
using ChartPeriod::Step;

namespace {

void useZone(const char *tz) {
    setenv("TZ", tz, 1);
    tzset();
}

constexpr const char *kNewYork = "EST5EDT,M3.2.0,M11.1.0";

} // namespace

void setUp() { useZone(kNewYork); }
void tearDown() {}


void test_arrows_stop_at_oldest_and_current() {
    Navigator nav = ChartPeriod::make(-2, 0, 0);
    TEST_ASSERT_FALSE(ChartPeriod::canStep(nav, Step::Forward)); // never into the future
    TEST_ASSERT_TRUE(ChartPeriod::step(nav, Step::Back));
    TEST_ASSERT_TRUE(ChartPeriod::step(nav, Step::Back));
    TEST_ASSERT_EQUAL_INT32(-2, nav.current);
    TEST_ASSERT_FALSE(ChartPeriod::step(nav, Step::Back));
    TEST_ASSERT_EQUAL_INT32(-2, nav.current);
    TEST_ASSERT_TRUE(ChartPeriod::step(nav, Step::Forward));
    TEST_ASSERT_EQUAL_INT32(-1, nav.current);
}

void test_navigator_clamps_and_handles_one_period() {
    Navigator nav = ChartPeriod::make(-2, 0, 30);
    TEST_ASSERT_EQUAL_INT32(0, nav.current);
    nav = ChartPeriod::make(-2, 0, -9);
    TEST_ASSERT_EQUAL_INT32(-2, nav.current);
    nav = ChartPeriod::make(3, 0, 0); // data dated after now
    TEST_ASSERT_EQUAL_INT32(0, nav.oldest);
    TEST_ASSERT_FALSE(ChartPeriod::canStep(nav, Step::Back));
    TEST_ASSERT_FALSE(ChartPeriod::canStep(nav, Step::Forward));
}


namespace {

int64_t localAt(int y, int m, int d, int hour) {
    tm t{};
    t.tm_year = y - 1900;
    t.tm_mon = m - 1;
    t.tm_mday = d;
    t.tm_hour = hour;
    t.tm_isdst = -1;
    return static_cast<int64_t>(mktime(&t));
}

time_t nowAt(int y, int m, int d, int hour) { return static_cast<time_t>(localAt(y, m, d, hour)); }

ChartPeriod::Window windowOf(ChartPeriod::Rolling kind, time_t now, int32_t period) {
    ChartPeriod::Window w;
    TEST_ASSERT_TRUE(ChartPeriod::rollingWindow(kind, now, period, w));
    return w;
}

int32_t oldestOf(ChartPeriod::Rolling kind, time_t now, uint32_t first_day) {
    int32_t oldest = 1;
    TEST_ASSERT_TRUE(ChartPeriod::oldestPeriod(kind, now, first_day, oldest));
    return oldest;
}

const char *englishShort(int month) {
    static const char *const kNames[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                         "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    return month >= 1 && month <= 12 ? kNames[month - 1] : nullptr;
}

const char *germanShort(int month) {
    static const char *const kNames[] = {"Jan", "Feb", "Mär", "Apr", "Mai", "Jun",
                                         "Jul", "Aug", "Sep", "Okt", "Nov", "Dez"};
    return month >= 1 && month <= 12 ? kNames[month - 1] : nullptr;
}

const char *japaneseShort(int month) {
    static const char *const kNames[] = {"1月", "2月", "3月", "4月", "5月", "6月",
                                         "7月", "8月", "9月", "10月", "11月", "12月"};
    return month >= 1 && month <= 12 ? kNames[month - 1] : nullptr;
}

constexpr ChartPeriod::Rolling kMonth = ChartPeriod::Rolling::Month;
constexpr ChartPeriod::Rolling kYear = ChartPeriod::Rolling::Year;

} // namespace

void test_month_window_is_the_last_30_days_ending_today() {
    const time_t now = nowAt(2026, 12, 28, 15);
    const ChartPeriod::Window w = windowOf(kMonth, now, 0);
    TEST_ASSERT_EQUAL_UINT32(20261129U, w.first_day);
    TEST_ASSERT_EQUAL_UINT32(20261228U, w.last_day);
    TEST_ASSERT_EQUAL_INT64(localAt(2026, 11, 29, 0), w.start);
    TEST_ASSERT_EQUAL_INT64(localAt(2026, 12, 29, 0), w.end); // the end of today
    TEST_ASSERT_EQUAL_INT64(30LL * 86400LL, static_cast<int64_t>(w.end) - w.start);
    // The window before ends the day before this one starts: no gap, no overlap.
    const ChartPeriod::Window before = windowOf(kMonth, now, -1);
    TEST_ASSERT_EQUAL_UINT32(20261030U, before.first_day);
    TEST_ASSERT_EQUAL_UINT32(20261128U, before.last_day);
    TEST_ASSERT_EQUAL_UINT32(w.start, before.end);
    // Any time of day gives the same window; the next day moves it on a day.
    TEST_ASSERT_EQUAL_UINT32(w.start, windowOf(kMonth, nowAt(2026, 12, 28, 0), 0).start);
    TEST_ASSERT_EQUAL_UINT32(w.start, windowOf(kMonth, nowAt(2026, 12, 28, 23), 0).start);
    TEST_ASSERT_EQUAL_UINT32(20261130U, windowOf(kMonth, nowAt(2026, 12, 29, 9), 0).first_day);
}

void test_month_window_crossing_daylight_saving_keeps_whole_local_days() {
    // Oct 17 - Nov 15, 2026 holds the Nov 1 fall back: 30 days and an hour.
    ChartPeriod::Window w = windowOf(kMonth, nowAt(2026, 11, 15, 10), 0);
    TEST_ASSERT_EQUAL_UINT32(20261017U, w.first_day);
    TEST_ASSERT_EQUAL_UINT32(20261115U, w.last_day);
    TEST_ASSERT_EQUAL_INT64(localAt(2026, 10, 17, 0), w.start);
    TEST_ASSERT_EQUAL_INT64(localAt(2026, 11, 16, 0), w.end);
    TEST_ASSERT_EQUAL_INT64(30LL * 86400LL + 3600LL, static_cast<int64_t>(w.end) - w.start);
    // Feb 19 - Mar 20, 2026 holds the Mar 8 spring forward: an hour short.
    w = windowOf(kMonth, nowAt(2026, 3, 20, 10), 0);
    TEST_ASSERT_EQUAL_UINT32(20260219U, w.first_day);
    TEST_ASSERT_EQUAL_INT64(30LL * 86400LL - 3600LL, static_cast<int64_t>(w.end) - w.start);
}

void test_year_window_is_the_last_12_months_by_date() {
    const time_t now = nowAt(2026, 12, 28, 15);
    const ChartPeriod::Window w = windowOf(kYear, now, 0);
    TEST_ASSERT_EQUAL_UINT32(20251229U, w.first_day);
    TEST_ASSERT_EQUAL_UINT32(20261228U, w.last_day);
    TEST_ASSERT_EQUAL_INT64(localAt(2025, 12, 29, 0), w.start);
    TEST_ASSERT_EQUAL_INT64(localAt(2026, 12, 29, 0), w.end);
    TEST_ASSERT_EQUAL_INT64(365LL * 86400LL, static_cast<int64_t>(w.end) - w.start); // both DST shifts inside
    const ChartPeriod::Window before = windowOf(kYear, now, -1);
    TEST_ASSERT_EQUAL_UINT32(20241229U, before.first_day);
    TEST_ASSERT_EQUAL_UINT32(20251228U, before.last_day);
    TEST_ASSERT_EQUAL_UINT32(w.start, before.end);
}

void test_year_window_on_the_29th_of_february() {
    const time_t now = nowAt(2028, 2, 29, 12);
    const ChartPeriod::Window w = windowOf(kYear, now, 0);
    TEST_ASSERT_EQUAL_UINT32(20270301U, w.first_day); // the day after Feb 28, 2027
    TEST_ASSERT_EQUAL_UINT32(20280229U, w.last_day);
    TEST_ASSERT_EQUAL_INT64(366LL * 86400LL, static_cast<int64_t>(w.end) - w.start);
    const ChartPeriod::Window before = windowOf(kYear, now, -1);
    TEST_ASSERT_EQUAL_UINT32(20260301U, before.first_day);
    TEST_ASSERT_EQUAL_UINT32(20270228U, before.last_day);
    TEST_ASSERT_EQUAL_UINT32(w.start, before.end);
}

void test_windows_need_a_trusted_clock_and_a_past_period() {
    ChartPeriod::Window w;
    TEST_ASSERT_FALSE(ChartPeriod::rollingWindow(kMonth, static_cast<time_t>(1000), 0, w));
    TEST_ASSERT_FALSE(ChartPeriod::rollingWindow(kMonth, nowAt(2026, 12, 28, 15), 1, w));
    TEST_ASSERT_FALSE(ChartPeriod::rollingWindow(kYear, nowAt(2026, 12, 28, 15), 1, w));
    TEST_ASSERT_FALSE(ChartPeriod::rollingWindow(kMonth, nowAt(2026, 12, 28, 15), -100000, w)); // before 1970
    TEST_ASSERT_FALSE(ChartPeriod::clockTrusted(static_cast<time_t>(1000)));
    TEST_ASSERT_TRUE(ChartPeriod::clockTrusted(nowAt(2026, 12, 28, 15)));
    int32_t oldest = 0;
    TEST_ASSERT_FALSE(ChartPeriod::oldestPeriod(kMonth, static_cast<time_t>(1000), 20261201U, oldest));
}

void test_oldest_period_is_the_window_holding_the_first_day() {
    const time_t now = nowAt(2026, 12, 28, 15);
    TEST_ASSERT_EQUAL_INT32(0, oldestOf(kMonth, now, 20261201U));
    TEST_ASSERT_EQUAL_INT32(0, oldestOf(kMonth, now, 20261129U));  // window 0's first day
    TEST_ASSERT_EQUAL_INT32(-1, oldestOf(kMonth, now, 20261128U)); // window -1's last day
    TEST_ASSERT_EQUAL_INT32(-1, oldestOf(kMonth, now, 20261030U));
    TEST_ASSERT_EQUAL_INT32(-2, oldestOf(kMonth, now, 20261029U));
    TEST_ASSERT_EQUAL_INT32(0, oldestOf(kMonth, now, 20270105U));  // dated after today
    TEST_ASSERT_EQUAL_INT32(0, oldestOf(kYear, now, 20251229U));
    TEST_ASSERT_EQUAL_INT32(-1, oldestOf(kYear, now, 20251228U));
    TEST_ASSERT_EQUAL_INT32(-2, oldestOf(kYear, now, 20231229U));
    TEST_ASSERT_EQUAL_INT32(-3, oldestOf(kYear, now, 20231228U));
    int32_t oldest = 0;
    TEST_ASSERT_FALSE(ChartPeriod::oldestPeriod(kMonth, now, 20261340U, oldest));
    TEST_ASSERT_FALSE(ChartPeriod::oldestPeriod(kYear, now, 20230229U, oldest)); // 2023 is not a leap year
}

void test_oldest_window_starts_before_the_first_record() {
    // History from Dec 1: the oldest window (the current one) starts Nov 29,
    // two days before anything was recorded; it holds the first day.
    const time_t now = nowAt(2026, 12, 28, 15);
    for (const ChartPeriod::Rolling kind : {kMonth, kYear}) {
        for (const uint32_t first_day : {20261201U, 20260704U, 20250102U, 20241231U}) {
            const int32_t oldest = oldestOf(kind, now, first_day);
            const ChartPeriod::Window w = windowOf(kind, now, oldest);
            TEST_ASSERT_TRUE(w.first_day <= first_day);
            TEST_ASSERT_TRUE(w.last_day >= first_day);
        }
    }
    TEST_ASSERT_EQUAL_UINT32(20261129U, windowOf(kMonth, now, oldestOf(kMonth, now, 20261201U)).first_day);
}

void test_month_ticks_every_fifth_day_ending_today() {
    const time_t now = nowAt(2026, 12, 28, 15);
    const ChartPeriod::Window w = windowOf(kMonth, now, 0);
    // The chart's first and last points: the middles of its 3 h slots.
    const int64_t first = static_cast<int64_t>(w.start) + 5400;
    const int64_t last = static_cast<int64_t>(w.end) - 5400;
    ChartPeriod::SpanTick ticks[ChartPeriod::kMaxSpanTicks];
    uint8_t count = 0;
    TEST_ASSERT_TRUE(ChartPeriod::monthWindowTicks(first, last, 7, ticks, count));
    TEST_ASSERT_EQUAL_UINT8(6, count);
    const int expected[] = {3, 8, 13, 18, 23, 28};
    for (uint8_t i = 0; i < count; ++i) {
        TEST_ASSERT_EQUAL_INT32(12, ticks[i].month);
        TEST_ASSERT_EQUAL_INT32(expected[i], ticks[i].day);
        TEST_ASSERT_EQUAL_INT64(localAt(2026, 12, expected[i], 12), ticks[i].at);
    }
    TEST_ASSERT_FALSE(ChartPeriod::monthWindowTicks(first, last, 5, ticks, count)); // six do not fit in five
}

void test_month_ticks_across_daylight_saving_name_their_days() {
    const ChartPeriod::Window w = windowOf(kMonth, nowAt(2026, 11, 15, 10), 0);
    ChartPeriod::SpanTick ticks[ChartPeriod::kMaxSpanTicks];
    uint8_t count = 0;
    TEST_ASSERT_TRUE(ChartPeriod::monthWindowTicks(static_cast<int64_t>(w.start) + 5400,
                                                   static_cast<int64_t>(w.end) - 5400, 7, ticks, count));
    TEST_ASSERT_EQUAL_UINT8(6, count);
    const int months[] = {10, 10, 10, 11, 11, 11};
    const int days[] = {21, 26, 31, 5, 10, 15};
    for (uint8_t i = 0; i < count; ++i) {
        TEST_ASSERT_EQUAL_INT32(months[i], ticks[i].month);
        TEST_ASSERT_EQUAL_INT32(days[i], ticks[i].day);
        const time_t at = static_cast<time_t>(ticks[i].at);
        tm local{};
        TEST_ASSERT_NOT_NULL(localtime_r(&at, &local));
        TEST_ASSERT_EQUAL_INT32(days[i], local.tm_mday);
    }
}

void test_year_ticks_every_second_month_inside_the_window() {
    ChartPeriod::Window w = windowOf(kYear, nowAt(2026, 12, 28, 15), 0);
    ChartPeriod::SpanTick ticks[ChartPeriod::kMaxSpanTicks];
    uint8_t count = 0;
    TEST_ASSERT_TRUE(ChartPeriod::yearWindowTicks(static_cast<int64_t>(w.start) + 43200,
                                                  static_cast<int64_t>(w.end) - 43200, 7, ticks, count));
    TEST_ASSERT_EQUAL_UINT8(6, count);
    for (uint8_t i = 0; i < count; ++i) {
        TEST_ASSERT_EQUAL_INT32(2026, ticks[i].year);
        TEST_ASSERT_EQUAL_INT32(1 + 2 * i, ticks[i].month);
    }
    // Jun 16, 2025 - Jun 15, 2026: Jul, Sep, Nov, Jan, Mar, May.
    w = windowOf(kYear, nowAt(2026, 6, 15, 15), 0);
    TEST_ASSERT_TRUE(ChartPeriod::yearWindowTicks(static_cast<int64_t>(w.start) + 43200,
                                                  static_cast<int64_t>(w.end) - 43200, 7, ticks, count));
    TEST_ASSERT_EQUAL_UINT8(6, count);
    const int years[] = {2025, 2025, 2025, 2026, 2026, 2026};
    const int months[] = {7, 9, 11, 1, 3, 5};
    for (uint8_t i = 0; i < count; ++i) {
        TEST_ASSERT_EQUAL_INT32(years[i], ticks[i].year);
        TEST_ASSERT_EQUAL_INT32(months[i], ticks[i].month);
    }
}


namespace {

int64_t localMidnight(int y, int m, int d) {
    tm t{};
    t.tm_year = y - 1900;
    t.tm_mon = m - 1;
    t.tm_mday = d;
    t.tm_isdst = -1;
    return static_cast<int64_t>(mktime(&t));
}

// Periods between two ticks of the same unit (days by civil date).
int64_t periodNumber(const ChartPeriod::SpanTick &t) {
    switch (t.unit) {
        case ChartPeriod::SpanUnit::Day: {
            tm noon{};
            noon.tm_year = t.year - 1900;
            noon.tm_mon = t.month - 1;
            noon.tm_mday = t.day;
            noon.tm_hour = 12;
            return static_cast<int64_t>(timegm(&noon)) / 86400;
        }
        case ChartPeriod::SpanUnit::Month: return static_cast<int64_t>(t.year) * 12 + (t.month - 1);
        case ChartPeriod::SpanUnit::Year: return t.year;
    }
    return 0;
}

// Every tick names the local period its time falls in, lies in the span,
// and the ticks are one fixed step apart: nothing skipped or named twice.
void checkSpan(int64_t first, int64_t last) {
    ChartPeriod::SpanTick ticks[ChartPeriod::kMaxSpanTicks];
    uint8_t count = 0;
    TEST_ASSERT_TRUE(ChartPeriod::spanTicks(first, last, ChartPeriod::kMaxSpanTicks, ticks, count));
    TEST_ASSERT_TRUE(count >= 2);
    TEST_ASSERT_TRUE(count <= ChartPeriod::kMaxSpanTicks);
    for (uint8_t i = 0; i < count; ++i) {
        TEST_ASSERT_TRUE(ticks[i].at >= first && ticks[i].at <= last);
        const time_t at = static_cast<time_t>(ticks[i].at);
        tm local{};
        TEST_ASSERT_NOT_NULL(localtime_r(&at, &local));
        TEST_ASSERT_EQUAL_INT32(ticks[i].year, local.tm_year + 1900);
        if (ticks[i].unit != ChartPeriod::SpanUnit::Year) TEST_ASSERT_EQUAL_INT32(ticks[i].month, local.tm_mon + 1);
        if (ticks[i].unit == ChartPeriod::SpanUnit::Day) TEST_ASSERT_EQUAL_INT32(ticks[i].day, local.tm_mday);
        TEST_ASSERT_TRUE(ticks[i].unit == ticks[0].unit);
        if (i >= 2) {
            TEST_ASSERT_EQUAL_INT64(periodNumber(ticks[1]) - periodNumber(ticks[0]),
                                    periodNumber(ticks[i]) - periodNumber(ticks[i - 1]));
        }
        if (i >= 1) TEST_ASSERT_TRUE(periodNumber(ticks[i]) > periodNumber(ticks[i - 1]));
    }
}

} // namespace

void test_span_ticks_13_months_name_every_second_month() {
    // Evenly spaced ticks over this span named 2026-01, 2026-03, 2026-05,
    // 2026-07, 2026-09, 2026-11 and 2027-01 only by luck; over other spans
    // they skipped or repeated months. Each label now sits mid-month.
    const int64_t first = localMidnight(2026, 1, 1);
    const int64_t last = localMidnight(2027, 2, 1);
    ChartPeriod::SpanTick ticks[ChartPeriod::kMaxSpanTicks];
    uint8_t count = 0;
    TEST_ASSERT_TRUE(ChartPeriod::spanTicks(first, last, 7, ticks, count));
    TEST_ASSERT_EQUAL_UINT8(7, count);
    const char *const expected[] = {"2026-01", "2026-03", "2026-05", "2026-07", "2026-09", "2026-11", "2027-01"};
    for (uint8_t i = 0; i < count; ++i) {
        char text[16];
        TEST_ASSERT_TRUE(ChartPeriod::formatSpanTick(ticks[i], text, sizeof(text)));
        TEST_ASSERT_EQUAL_STRING(expected[i], text);
    }
    // Mid-March 2026 in New York (the 23 h day included).
    TEST_ASSERT_EQUAL_INT64(1772341200LL + (31LL * 86400LL - 3600LL) / 2, ticks[1].at);
}

void test_span_ticks_pick_the_shortest_step_that_fits() {
    struct Case {
        int y0, m0, d0, y1, m1, d1;
        ChartPeriod::SpanUnit unit;
        int64_t every;
        uint8_t count;
    };
    const Case cases[] = {
        {2026, 12, 15, 2026, 12, 25, ChartPeriod::SpanUnit::Day, 2, 5},    // 10 days
        {2026, 12, 1, 2026, 12, 6, ChartPeriod::SpanUnit::Day, 1, 5},      // 5 days
        {2026, 10, 1, 2026, 12, 1, ChartPeriod::SpanUnit::Day, 14, 4},     // 2 months
        {2026, 3, 1, 2026, 9, 1, ChartPeriod::SpanUnit::Month, 1, 6},      // 6 months
        {2024, 3, 10, 2027, 3, 10, ChartPeriod::SpanUnit::Month, 6, 6},    // 3 years
        {2000, 1, 1, 2030, 1, 1, ChartPeriod::SpanUnit::Year, 5, 6},       // 30 years
    };
    for (const Case &c : cases) {
        const int64_t first = localMidnight(c.y0, c.m0, c.d0);
        const int64_t last = localMidnight(c.y1, c.m1, c.d1);
        ChartPeriod::SpanTick ticks[ChartPeriod::kMaxSpanTicks];
        uint8_t count = 0;
        TEST_ASSERT_TRUE(ChartPeriod::spanTicks(first, last, 7, ticks, count));
        TEST_ASSERT_TRUE(ticks[0].unit == c.unit);
        TEST_ASSERT_EQUAL_UINT8(c.count, count);
        TEST_ASSERT_EQUAL_INT64(c.every, periodNumber(ticks[1]) - periodNumber(ticks[0]));
        checkSpan(first, last);
    }
}

void test_span_ticks_hold_for_many_spans_and_zones() {
    const char *const zones[] = {kNewYork, "UTC0", "AEST-10AEDT,M10.1.0,M4.1.0/3"};
    for (const char *zone : zones) {
        useZone(zone);
        const int64_t start = localMidnight(2025, 11, 2) + 7 * 3600;
        for (int64_t days = 7; days <= 30 * 366; days = days * 5 / 4 + 1) {
            checkSpan(start, start + days * 86400);
        }
    }
}

void test_span_ticks_reject_bad_input_and_format() {
    ChartPeriod::SpanTick ticks[ChartPeriod::kMaxSpanTicks];
    uint8_t count = 0;
    const int64_t first = localMidnight(2026, 1, 1);
    TEST_ASSERT_FALSE(ChartPeriod::spanTicks(first, first - 1, 7, ticks, count));
    TEST_ASSERT_FALSE(ChartPeriod::spanTicks(first, first + 86400, 0, ticks, count));
    TEST_ASSERT_FALSE(ChartPeriod::spanTicks(first, first + 86400, ChartPeriod::kMaxSpanTicks + 1, ticks, count));
    TEST_ASSERT_FALSE(ChartPeriod::spanTicks(first, first + 86400, 7, nullptr, count));
    ChartPeriod::SpanTick day;
    day.unit = ChartPeriod::SpanUnit::Day;
    day.year = 2026;
    day.month = 12;
    day.day = 4;
    char text[8];
    TEST_ASSERT_TRUE(ChartPeriod::formatSpanTick(day, text, sizeof(text)));
    TEST_ASSERT_EQUAL_STRING("12-04", text);
    day.unit = ChartPeriod::SpanUnit::Year;
    TEST_ASSERT_TRUE(ChartPeriod::formatSpanTick(day, text, sizeof(text)));
    TEST_ASSERT_EQUAL_STRING("2026", text);
    day.unit = ChartPeriod::SpanUnit::Month;
    TEST_ASSERT_FALSE(ChartPeriod::formatSpanTick(day, text, 7)); // "2026-12" needs 8
}

void test_template_fills_every_token_in_any_order() {
    char out[32];
    const ChartPeriod::Token tokens[] = {{"{month}", "Oct"}, {"{year}", "2026"}};
    TEST_ASSERT_TRUE(ChartPeriod::fillTemplate("{month} {year}", tokens, 2, out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("Oct 2026", out);
    TEST_ASSERT_TRUE(ChartPeriod::fillTemplate("{year}年{month}", tokens, 2, out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("2026年Oct", out);
}

void test_template_rejects_bad_templates_and_short_buffers() {
    char out[9];
    const ChartPeriod::Token tokens[] = {{"{month}", "Oct"}, {"{year}", "2026"}};
    TEST_ASSERT_FALSE(ChartPeriod::fillTemplate("{month}", tokens, 2, out, sizeof(out)));
    TEST_ASSERT_FALSE(ChartPeriod::fillTemplate("{year} {year} {month}", tokens, 2, out, sizeof(out)));
    TEST_ASSERT_FALSE(ChartPeriod::fillTemplate("{month} {year}", tokens, 2, out, 8));
    TEST_ASSERT_TRUE(ChartPeriod::fillTemplate("{month} {year}", tokens, 2, out, 9));
}

void test_window_titles_in_three_languages() {
    const time_t now = nowAt(2026, 12, 28, 15);
    const ChartPeriod::Window month = windowOf(kMonth, now, 0);
    const ChartPeriod::Window year = windowOf(kYear, now, 0);
    char out[48];
    TEST_ASSERT_TRUE(ChartPeriod::formatWindowTitle(kMonth, month, "{month} {day}", "{month} {year}", &englishShort,
                                                    out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("Nov 29 \u2013 Dec 28", out);
    TEST_ASSERT_TRUE(ChartPeriod::formatWindowTitle(kYear, year, "{month} {day}", "{month} {year}", &englishShort,
                                                    out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("Dec 2025 \u2013 Dec 2026", out);
    TEST_ASSERT_TRUE(ChartPeriod::formatWindowTitle(kMonth, month, "{day}. {month}", "{month} {year}", &germanShort,
                                                    out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("29. Nov \u2013 28. Dez", out);
    TEST_ASSERT_TRUE(ChartPeriod::formatWindowTitle(kMonth, month, "{month}{day}日", "{year}年{month}", &japaneseShort,
                                                    out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("11月29日 \u2013 12月28日", out);
    TEST_ASSERT_TRUE(ChartPeriod::formatWindowTitle(kYear, year, "{month}{day}日", "{year}年{month}", &japaneseShort,
                                                    out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("2025年12月 \u2013 2026年12月", out);
    // Too small, a bad template, a bad day key.
    TEST_ASSERT_FALSE(ChartPeriod::formatWindowTitle(kMonth, month, "{month} {day}", "{month} {year}", &englishShort,
                                                     out, 10));
    TEST_ASSERT_FALSE(ChartPeriod::formatWindowTitle(kMonth, month, "{month}", "{month} {year}", &englishShort, out,
                                                     sizeof(out)));
    ChartPeriod::Window bad = month;
    bad.first_day = 20261131U;
    TEST_ASSERT_FALSE(ChartPeriod::formatWindowTitle(kMonth, bad, "{month} {day}", "{month} {year}", &englishShort,
                                                     out, sizeof(out)));
}

void test_window_ends_match_the_title() {
    const time_t now = nowAt(2026, 12, 29, 7);
    const ChartPeriod::Window month = windowOf(kMonth, now, 0);
    char from[ChartPeriod::kWindowEndCapacity];
    char to[ChartPeriod::kWindowEndCapacity];
    TEST_ASSERT_TRUE(ChartPeriod::formatWindowEnds(kMonth, month, "{month} {day}", "{month} {year}", &englishShort,
                                                   from, sizeof(from), to, sizeof(to)));
    TEST_ASSERT_EQUAL_STRING("Nov 30", from);
    TEST_ASSERT_EQUAL_STRING("Dec 29", to);
    char title[48];
    TEST_ASSERT_TRUE(ChartPeriod::formatWindowTitle(kMonth, month, "{month} {day}", "{month} {year}", &englishShort,
                                                    title, sizeof(title)));
    TEST_ASSERT_EQUAL_STRING("Nov 30 \u2013 Dec 29", title);
    // An end that does not fit its buffer.
    TEST_ASSERT_FALSE(ChartPeriod::formatWindowEnds(kMonth, month, "{month} {day}", "{month} {year}", &englishShort,
                                                    from, 6, to, sizeof(to)));
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_arrows_stop_at_oldest_and_current);
    RUN_TEST(test_navigator_clamps_and_handles_one_period);
    RUN_TEST(test_month_window_is_the_last_30_days_ending_today);
    RUN_TEST(test_month_window_crossing_daylight_saving_keeps_whole_local_days);
    RUN_TEST(test_year_window_is_the_last_12_months_by_date);
    RUN_TEST(test_year_window_on_the_29th_of_february);
    RUN_TEST(test_windows_need_a_trusted_clock_and_a_past_period);
    RUN_TEST(test_oldest_period_is_the_window_holding_the_first_day);
    RUN_TEST(test_oldest_window_starts_before_the_first_record);
    RUN_TEST(test_month_ticks_every_fifth_day_ending_today);
    RUN_TEST(test_month_ticks_across_daylight_saving_name_their_days);
    RUN_TEST(test_year_ticks_every_second_month_inside_the_window);
    RUN_TEST(test_span_ticks_13_months_name_every_second_month);
    RUN_TEST(test_span_ticks_pick_the_shortest_step_that_fits);
    RUN_TEST(test_span_ticks_hold_for_many_spans_and_zones);
    RUN_TEST(test_span_ticks_reject_bad_input_and_format);
    RUN_TEST(test_template_fills_every_token_in_any_order);
    RUN_TEST(test_template_rejects_bad_templates_and_short_buffers);
    RUN_TEST(test_window_titles_in_three_languages);
    RUN_TEST(test_window_ends_match_the_title);
    return UNITY_END();
}
