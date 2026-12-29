// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stddef.h>
#include <stdint.h>
#include <time.h>

// The periods the long chart ranges show (docs/CHARTS_HISTORY.md). Month and
// Year are rolling windows of whole local days ending today: Month the last
// 30 days, Year the last 12 months (from the day after today's date one year
// ago). The ‹ › arrows step one whole window. A period is a single integer:
// 0 is the window ending today, -1 the window before it, and so on, so
// stepping and its limits are plain integer arithmetic and a window follows
// today as the date changes.
namespace ChartPeriod {

// The window on show and how far the arrows may go: back to the oldest window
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
// Moves one window; false (unchanged) at the limit.
bool step(Navigator &nav, Step step);

// True once the clock is trusted (after Config::TIME_VALID_EPOCH): before
// that there is no "today" for a window to end on.
bool clockTrusted(time_t epoch);

enum class Rolling : uint8_t { Month, Year };
constexpr int32_t kMonthWindowDays = 30;

// One window: [start, end) in UTC seconds, from local midnight on its first
// day to local midnight after its last, and those two days as day keys
// (YYYYMMDD). A window crossing a daylight saving change is an hour shorter
// or longer than its days times 24 hours.
struct Window {
    uint32_t start = 0;
    uint32_t end = 0;
    uint32_t first_day = 0;
    uint32_t last_day = 0;
};

// Window `period` (0 or less) of `kind` at `now`. Month window p holds the 30
// days ending 30 x -p days before today. Year window p ends on today's date
// -p years earlier (the 29th of February becomes the 28th in other years) and
// starts the day after the end of the window before it, so windows never
// overlap or leave a gap: 365 days, or 366 across a 29th of February. False
// for a period above 0, an untrusted clock or a date mktime cannot represent.
bool rollingWindow(Rolling kind, time_t now, int32_t period, Window &out);

// The oldest period whose window holds the day `first_day` (a day key) or a
// later day, at `now`; 0 when `first_day` is in the current window or later.
// False for an untrusted clock or a malformed day key.
bool oldestPeriod(Rolling kind, time_t now, uint32_t first_day, int32_t &oldest);

// The Month chart's time labels: the day of the month on every fifth day
// counting back from the day holding `last`, each placed at the middle of its
// own local day, so every label names the day under it and the rightmost
// label is the window's last day. Over a 30-day window that is six labels.
// Every fifth day is our pick: six numbers fit the seven time labels every
// chart already has.
constexpr int32_t kMonthTickDayStep = 5;

// The Year chart's time labels: every second month from January (Jan, Mar,
// May, Jul, Sep, Nov) whose middle lies in [first, last], each placed at the
// middle of its own local month, so every label names the month under it and
// the steps are regular. Evenly spaced ticks cannot do this: a year does not
// divide into equal steps that land in alternate months. Two months per label
// is our pick; a 12-month window holds six or seven of them.
constexpr int32_t kYearTickMonthStep = 2;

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
// The Month labels (kMonthTickDayStep, unit Day) and the Year labels
// (kYearTickMonthStep, unit Month), oldest first. False for the inputs
// spanTicks refuses or when more than max_count labels would be needed.
bool monthWindowTicks(int64_t first, int64_t last, uint8_t max_count, SpanTick *out, uint8_t &count);
bool yearWindowTicks(int64_t first, int64_t last, uint8_t max_count, SpanTick *out, uint8_t &count);
// "MM-DD" (Day), "YYYY-MM" (Month) or "YYYY" (Year). False if it does not fit.
bool formatSpanTick(const SpanTick &tick, char *out, size_t len);

// One token of a title template and its text.
struct Token {
    const char *name; // e.g. "{month}"
    const char *text;
};
// Fills a title template in which every token appears exactly once, e.g.
// "{month} {day}" -> "Nov 29", "{day}. {month}" -> "29. Nov",
// "{year}年{month}" -> "2026年12月". False if a token is missing or repeated or
// the result does not fit.
bool fillTemplate(const char *title_template, const Token *tokens, size_t token_count, char *out, size_t len);

// Between a window's first and last day in its title, with a space either
// side (U+2013, in every UI font: tools/check_ui_font_coverage.py).
constexpr const char *kTitleDash = "\u2013";
// Room for one end of a window's title (formatWindowEnds).
constexpr size_t kWindowEndCapacity = 48;

// A window's first and last day as its title shows them (formatWindowTitle),
// each on its own, for a title that breaks between them
// (ui/ChartHeaderTitle.h). False as formatWindowTitle.
bool formatWindowEnds(Rolling kind, const Window &window, const char *day_template, const char *month_template,
                      const char *(*month_name)(int month), char *from, size_t from_len, char *to, size_t to_len);

// A window's title: its first and last day joined by " – ". Month: each day
// from `day_template` ("{month}" and "{day}"), e.g. "Nov 29 – Dec 28". Year:
// each day's month from `month_template` ("{month}" and "{year}"), e.g.
// "Dec 2025 – Dec 2026". `month_name` gives the name of month 1..12 (the
// language's short names). False for a bad template or day key, or when the
// title does not fit.
bool formatWindowTitle(Rolling kind, const Window &window, const char *day_template, const char *month_template,
                       const char *(*month_name)(int month), char *out, size_t len);

} // namespace ChartPeriod
