// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stddef.h>
#include <stdint.h>
#include <time.h>

// The calendar periods the long chart ranges show (docs/CHARTS_HISTORY.md):
// one local month or one local year, stepped with the ‹ › arrows. A period is
// a single integer (a month index or a year), so stepping and its limits are
// plain integer arithmetic.
namespace ChartPeriod {

// Month index: year * 12 + (month - 1), month 1..12.
constexpr int32_t monthIndex(int32_t year, int32_t month) { return year * 12 + (month - 1); }
constexpr int32_t monthYear(int32_t index) { return index / 12; }
constexpr int32_t monthOfYear(int32_t index) { return index % 12 + 1; }

// Day key YYYYMMDD -> month index / year.
constexpr int32_t monthIndexOfDayKey(uint32_t day_key) {
    return monthIndex(static_cast<int32_t>(day_key / 10000U), static_cast<int32_t>((day_key / 100U) % 100U));
}
constexpr int32_t yearOfDayKey(uint32_t day_key) { return static_cast<int32_t>(day_key / 10000U); }

// The period on show and how far the arrows may go: back to the oldest period
// with data, forward to the current one (never into the future).
struct Navigator {
    int32_t oldest = 0;
    int32_t latest = 0;
    int32_t current = 0;
};
enum class Step : uint8_t { Back, Forward };

// A navigator showing `current`, kept inside [oldest, latest]. An oldest
// after latest (data dated in the future) is treated as latest alone.
Navigator make(int32_t oldest, int32_t latest, int32_t current);
bool canStep(const Navigator &nav, Step step);
// Moves one period; false (unchanged) at the limit.
bool step(Navigator &nav, Step step);

// [start, end) in UTC seconds of a local month / local year, from local
// midnight on its first day to local midnight on the first day of the next.
// False for a period mktime cannot represent.
bool localMonthBounds(int32_t month_index, uint32_t &start, uint32_t &end);
bool localYearBounds(int32_t year, uint32_t &start, uint32_t &end);

// The local month index / year of `epoch`; false unless the time is trusted
// (after Config::TIME_VALID_EPOCH).
bool localMonthIndexAt(time_t epoch, int32_t &month_index);
bool localYearAt(time_t epoch, int32_t &year);

// The Year chart's time labels: every second month from January (Jan, Mar,
// May, Jul, Sep, Nov), each placed at the middle of its own local month, so
// every label names the month under it and the steps are regular. Evenly
// spaced ticks cannot do this: a year does not divide into equal steps that
// land in alternate months (seven ticks over 2026 fall in Jan, Mar, May, Jul,
// Sep, Oct, Dec). Two months per label is our pick; six names fit in the
// seven time labels every chart already has.
constexpr int32_t kYearTickMonthStep = 2;
constexpr uint8_t kYearTickCount = 12 / kYearTickMonthStep;
struct MonthTick {
    int32_t month = 0; // 1..12
    int64_t at = 0;    // UTC seconds, the middle of the local month
};
// False for a year whose months mktime cannot represent.
bool yearMonthTicks(int32_t year, MonthTick (&out)[kYearTickCount]);

// The Lifetime chart's time labels, over any span [first, last]. Like the
// Year chart, each label names one calendar period and sits at that period's
// middle, so the name under a label is always right and the labels are
// evenly spread with no period skipped twice or named twice. The period is
// the shortest of these steps that keeps the labels to max_count: every
// 1, 2, 7 or 14 days, every 1, 2, 3, 4 or 6 months (Jan-aligned), or every 1,
// 2, 5, 10, 20, 50 or 100 years. A period is labelled when its middle lies in
// [first, last]. The step list is our pick.
enum class SpanUnit : uint8_t { Day, Month, Year };
constexpr uint8_t kMaxSpanTicks = 7;
struct SpanTick {
    SpanUnit unit = SpanUnit::Day;
    int32_t year = 0;
    int32_t month = 0; // 1..12 (Day and Month)
    int32_t day = 0;   // 1..31 (Day)
    int64_t at = 0;    // UTC seconds, the middle of the local period
};
// False when max_count is 0 or over kMaxSpanTicks, first > last, a local
// date cannot be represented, or even 100-year steps need more labels.
bool spanTicks(int64_t first, int64_t last, uint8_t max_count, SpanTick *out, uint8_t &count);
// "MM-DD" (Day), "YYYY-MM" (Month) or "YYYY" (Year). False if it does not fit.
bool formatSpanTick(const SpanTick &tick, char *out, size_t len);

// Fills a title template: "{month}" becomes `month_name` and "{year}" the
// year, each exactly once (e.g. "{month} {year}" -> "Oct 2026",
// "{year}年{month}" -> "2026年10月"). False if a token is missing or repeated
// or the result does not fit.
bool formatTitle(const char *title_template, const char *month_name, int32_t year, char *out, size_t len);

} // namespace ChartPeriod
