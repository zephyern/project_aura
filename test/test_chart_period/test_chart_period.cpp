// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include <unity.h>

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

void test_month_index_round_trips() {
    const int32_t oct = ChartPeriod::monthIndex(2026, 10);
    TEST_ASSERT_EQUAL_INT32(2026, ChartPeriod::monthYear(oct));
    TEST_ASSERT_EQUAL_INT32(10, ChartPeriod::monthOfYear(oct));
    TEST_ASSERT_EQUAL_INT32(ChartPeriod::monthIndex(2027, 1), oct + 3);
    TEST_ASSERT_EQUAL_INT32(oct, ChartPeriod::monthIndexOfDayKey(20261031));
    TEST_ASSERT_EQUAL_INT32(2026, ChartPeriod::yearOfDayKey(20261031));
}

void test_arrows_stop_at_oldest_and_current() {
    Navigator nav = ChartPeriod::make(10, 12, 12);
    TEST_ASSERT_FALSE(ChartPeriod::canStep(nav, Step::Forward)); // never into the future
    TEST_ASSERT_TRUE(ChartPeriod::step(nav, Step::Back));
    TEST_ASSERT_TRUE(ChartPeriod::step(nav, Step::Back));
    TEST_ASSERT_EQUAL_INT32(10, nav.current);
    TEST_ASSERT_FALSE(ChartPeriod::step(nav, Step::Back));
    TEST_ASSERT_EQUAL_INT32(10, nav.current);
    TEST_ASSERT_TRUE(ChartPeriod::step(nav, Step::Forward));
    TEST_ASSERT_EQUAL_INT32(11, nav.current);
}

void test_navigator_clamps_and_handles_one_period() {
    Navigator nav = ChartPeriod::make(10, 12, 40);
    TEST_ASSERT_EQUAL_INT32(12, nav.current);
    nav = ChartPeriod::make(10, 12, 3);
    TEST_ASSERT_EQUAL_INT32(10, nav.current);
    nav = ChartPeriod::make(15, 12, 12); // data dated after now
    TEST_ASSERT_EQUAL_INT32(12, nav.oldest);
    TEST_ASSERT_FALSE(ChartPeriod::canStep(nav, Step::Back));
    TEST_ASSERT_FALSE(ChartPeriod::canStep(nav, Step::Forward));
}

void test_local_month_bounds_follow_the_zone() {
    uint32_t start = 0;
    uint32_t end = 0;
    TEST_ASSERT_TRUE(ChartPeriod::localMonthBounds(ChartPeriod::monthIndex(2026, 10), start, end));
    TEST_ASSERT_EQUAL_UINT32(1790827200U, start); // 2026-10-01T00:00-04:00
    TEST_ASSERT_EQUAL_UINT32(31U * 86400U, end - start);
    // November has the fall-back day: 30 days plus one hour.
    uint32_t nov_start = 0;
    uint32_t nov_end = 0;
    TEST_ASSERT_TRUE(ChartPeriod::localMonthBounds(ChartPeriod::monthIndex(2026, 11), nov_start, nov_end));
    TEST_ASSERT_EQUAL_UINT32(end, nov_start);
    TEST_ASSERT_EQUAL_UINT32(30U * 86400U + 3600U, nov_end - nov_start);
    // December -> January crosses the year.
    TEST_ASSERT_TRUE(ChartPeriod::localMonthBounds(ChartPeriod::monthIndex(2026, 12), start, end));
    TEST_ASSERT_EQUAL_UINT32(31U * 86400U, end - start);
}

void test_local_year_bounds() {
    uint32_t start = 0;
    uint32_t end = 0;
    TEST_ASSERT_TRUE(ChartPeriod::localYearBounds(2026, start, end));
    TEST_ASSERT_EQUAL_UINT32(1767243600U, start); // 2026-01-01T00:00-05:00
    TEST_ASSERT_EQUAL_UINT32(365U * 86400U, end - start);
    TEST_ASSERT_TRUE(ChartPeriod::localYearBounds(2028, start, end));
    TEST_ASSERT_EQUAL_UINT32(366U * 86400U, end - start);
}

void test_period_at_time_uses_local_zone() {
    int32_t month = 0;
    int32_t year = 0;
    // 2027-01-01T03:00Z is still 2026-12-31 in New York.
    TEST_ASSERT_TRUE(ChartPeriod::localMonthIndexAt(1798772400, month));
    TEST_ASSERT_EQUAL_INT32(ChartPeriod::monthIndex(2026, 12), month);
    TEST_ASSERT_TRUE(ChartPeriod::localYearAt(1798772400, year));
    TEST_ASSERT_EQUAL_INT32(2026, year);
    useZone("UTC0");
    TEST_ASSERT_TRUE(ChartPeriod::localMonthIndexAt(1798772400, month));
    TEST_ASSERT_EQUAL_INT32(ChartPeriod::monthIndex(2027, 1), month);
}

void test_period_needs_trusted_time() {
    int32_t month = 0;
    int32_t year = 0;
    TEST_ASSERT_FALSE(ChartPeriod::localMonthIndexAt(1000, month));
    TEST_ASSERT_FALSE(ChartPeriod::localYearAt(1000, year));
}

void test_year_ticks_name_every_second_month_at_its_middle() {
    ChartPeriod::MonthTick ticks[ChartPeriod::kYearTickCount];
    TEST_ASSERT_TRUE(ChartPeriod::yearMonthTicks(2026, ticks));
    const int32_t expected[] = {1, 3, 5, 7, 9, 11};
    TEST_ASSERT_EQUAL_UINT8(6, ChartPeriod::kYearTickCount);
    int64_t previous = 0;
    for (uint8_t i = 0; i < ChartPeriod::kYearTickCount; ++i) {
        TEST_ASSERT_EQUAL_INT32(expected[i], ticks[i].month);
        // The tick sits inside its own month, so the name under it is right.
        int32_t month_index = 0;
        TEST_ASSERT_TRUE(ChartPeriod::localMonthIndexAt(static_cast<time_t>(ticks[i].at), month_index));
        TEST_ASSERT_EQUAL_INT32(ChartPeriod::monthIndex(2026, expected[i]), month_index);
        TEST_ASSERT_TRUE(ticks[i].at > previous);
        previous = ticks[i].at;
    }
    // Middle of local September 2026 in New York: Sep 1 00:00 EDT + 15 days.
    TEST_ASSERT_EQUAL_INT64(1788235200LL + 15LL * 86400LL, ticks[4].at);
    // Middle of local March (23 h DST day included): 30 days 11.5 h after Mar 1.
    TEST_ASSERT_EQUAL_INT64(1772341200LL + (31LL * 86400LL - 3600LL) / 2, ticks[1].at);
}

void test_year_ticks_hold_in_a_leap_year_and_other_zone() {
    useZone("UTC0");
    ChartPeriod::MonthTick ticks[ChartPeriod::kYearTickCount];
    TEST_ASSERT_TRUE(ChartPeriod::yearMonthTicks(2028, ticks));
    for (uint8_t i = 0; i < ChartPeriod::kYearTickCount; ++i) {
        int32_t month_index = 0;
        TEST_ASSERT_TRUE(ChartPeriod::localMonthIndexAt(static_cast<time_t>(ticks[i].at), month_index));
        TEST_ASSERT_EQUAL_INT32(ChartPeriod::monthIndex(2028, 1 + 2 * i), month_index);
    }
    TEST_ASSERT_EQUAL_INT64(1830297600LL + 31LL * 86400LL / 2, ticks[0].at); // 2028-01-16T12:00Z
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

void test_title_fills_both_tokens_in_either_order() {
    char out[32];
    TEST_ASSERT_TRUE(ChartPeriod::formatTitle("{month} {year}", "Oct", 2026, out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("Oct 2026", out);
    TEST_ASSERT_TRUE(ChartPeriod::formatTitle("{year}年{month}", "10月", 2026, out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("2026年10月", out);
}

void test_title_rejects_bad_templates_and_short_buffers() {
    char out[8];
    TEST_ASSERT_FALSE(ChartPeriod::formatTitle("{month}", "Oct", 2026, out, sizeof(out)));
    TEST_ASSERT_FALSE(ChartPeriod::formatTitle("{year} {year} {month}", "Oct", 2026, out, sizeof(out)));
    TEST_ASSERT_FALSE(ChartPeriod::formatTitle("{month} {year}", "October", 2026, out, sizeof(out)));
    TEST_ASSERT_TRUE(ChartPeriod::formatTitle("{month} {year}", "Oct", 2026, out, 9));
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_month_index_round_trips);
    RUN_TEST(test_arrows_stop_at_oldest_and_current);
    RUN_TEST(test_navigator_clamps_and_handles_one_period);
    RUN_TEST(test_local_month_bounds_follow_the_zone);
    RUN_TEST(test_local_year_bounds);
    RUN_TEST(test_period_at_time_uses_local_zone);
    RUN_TEST(test_period_needs_trusted_time);
    RUN_TEST(test_year_ticks_name_every_second_month_at_its_middle);
    RUN_TEST(test_year_ticks_hold_in_a_leap_year_and_other_zone);
    RUN_TEST(test_span_ticks_13_months_name_every_second_month);
    RUN_TEST(test_span_ticks_pick_the_shortest_step_that_fits);
    RUN_TEST(test_span_ticks_hold_for_many_spans_and_zones);
    RUN_TEST(test_span_ticks_reject_bad_input_and_format);
    RUN_TEST(test_title_fills_both_tokens_in_either_order);
    RUN_TEST(test_title_rejects_bad_templates_and_short_buffers);
    return UNITY_END();
}
