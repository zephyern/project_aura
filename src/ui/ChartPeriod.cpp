// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/ChartPeriod.h"

#include <stdio.h>
#include <string.h>

#include "config/AppConfig.h"
#include "core/LocalDate.h"

namespace ChartPeriod {
namespace {

constexpr int32_t kTmYearBase = 1900;
constexpr const char *kMonthToken = "{month}";
constexpr const char *kYearToken = "{year}";
constexpr const char *kDayToken = "{day}";
// Year windows are counted back with a loop; no history reaches this far.
constexpr int32_t kMaxYearsBack = 1000;

bool trustedLocal(time_t epoch, tm &out) {
    return clockTrusted(epoch) && LocalDate::localtimeInto(epoch, out);
}

// One local calendar day, normalised (day 32 of a month is day 1 of the next).
struct Date {
    int32_t year = 0;
    int32_t month = 0;
    int32_t day = 0;
};

// Local midnight of `date` (out of range fields roll over) in UTC seconds,
// and the date it normalised to.
bool localDayStart(Date date, int64_t &start, Date &normalised) {
    tm local{};
    local.tm_year = date.year - kTmYearBase;
    local.tm_mon = date.month - 1;
    local.tm_mday = date.day;
    local.tm_isdst = -1; // let the zone rules decide
    const time_t epoch = mktime(&local);
    if (epoch == static_cast<time_t>(-1)) return false;
    start = static_cast<int64_t>(epoch);
    normalised = Date{local.tm_year + kTmYearBase, local.tm_mon + 1, local.tm_mday};
    return true;
}

// Days since 1970-01-01 of a civil date (H. Hinnant's days_from_civil), so
// every-n-days labels keep their days as the chart grows.
int64_t civilDayNumber(const Date &d) {
    const int64_t y = static_cast<int64_t>(d.year) - (d.month <= 2 ? 1 : 0);
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const int64_t yoe = y - era * 400;
    const int64_t mp = (d.month + 9) % 12;
    const int64_t doy = (153 * mp + 2) / 5 + d.day - 1;
    const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

// The civil date of a day number (H. Hinnant's civil_from_days).
Date civilDate(int64_t days) {
    const int64_t z = days + 719468;
    const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const int64_t doe = z - era * 146097;
    const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const int64_t mp = (5 * doy + 2) / 153;
    const int64_t day = doy - (153 * mp + 2) / 5 + 1;
    const int64_t month = mp < 10 ? mp + 3 : mp - 9;
    const int64_t year = yoe + era * 400 + (month <= 2 ? 1 : 0);
    return Date{static_cast<int32_t>(year), static_cast<int32_t>(month), static_cast<int32_t>(day)};
}

bool leapYear(int32_t year) { return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0; }

int32_t daysInMonth(int32_t year, int32_t month) {
    static constexpr int32_t kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return month == 2 && leapYear(year) ? 29 : kDays[month - 1];
}

uint32_t dayKeyOf(const Date &d) {
    return static_cast<uint32_t>(d.year) * 10000U + static_cast<uint32_t>(d.month) * 100U +
           static_cast<uint32_t>(d.day);
}

bool dateOfDayKey(uint32_t day_key, Date &out) {
    const Date d{static_cast<int32_t>(day_key / 10000U), static_cast<int32_t>((day_key / 100U) % 100U),
                 static_cast<int32_t>(day_key % 100U)};
    if (d.year < 1970 || d.month < 1 || d.month > 12 || d.day < 1 || d.day > daysInMonth(d.year, d.month)) {
        return false;
    }
    out = d;
    return true;
}

bool todayAt(time_t now, Date &today) {
    tm local{};
    if (!trustedLocal(now, local)) return false;
    today = Date{local.tm_year + kTmYearBase, local.tm_mon + 1, local.tm_mday};
    return true;
}

// The day number of the last day of the window `back` windows before the
// current one (docs/CHARTS_HISTORY.md).
int64_t lastDayOf(Rolling kind, const Date &today, int64_t back) {
    if (kind == Rolling::Month) return civilDayNumber(today) - static_cast<int64_t>(kMonthWindowDays) * back;
    const int32_t year = today.year - static_cast<int32_t>(back);
    const int32_t days = daysInMonth(year, today.month);
    return civilDayNumber(Date{year, today.month, today.day < days ? today.day : days});
}

// The middle of the local day `day` in UTC seconds.
bool dayMiddle(const Date &day, int64_t &middle) {
    int64_t start = 0;
    int64_t end = 0;
    Date here;
    Date after;
    if (!localDayStart(day, start, here) || !localDayStart(Date{here.year, here.month, here.day + 1}, end, after) ||
        end <= start) {
        return false;
    }
    middle = start + (end - start) / 2;
    return true;
}

bool inEpochRange(int64_t epoch) { return epoch > 0 && epoch <= static_cast<int64_t>(UINT32_MAX); }

bool findOnce(const char *text, const char *token, const char *&at) {
    at = strstr(text, token);
    return at && !strstr(at + strlen(token), token);
}


struct SpanStep {
    SpanUnit unit;
    int32_t every;
};

// Shortest first (spanTicks takes the first that fits).
constexpr SpanStep kSpanSteps[] = {
    {SpanUnit::Day, 1},    {SpanUnit::Day, 2},    {SpanUnit::Day, 7},    {SpanUnit::Day, 14},
    {SpanUnit::Month, 1},  {SpanUnit::Month, 2},  {SpanUnit::Month, 3},  {SpanUnit::Month, 4},
    {SpanUnit::Month, 6},  {SpanUnit::Year, 1},   {SpanUnit::Year, 2},   {SpanUnit::Year, 5},
    {SpanUnit::Year, 10},  {SpanUnit::Year, 20},  {SpanUnit::Year, 50},  {SpanUnit::Year, 100},
};

// At least the longest a period of each unit can be (counting every day as
// a 25 h DST day), so a span holding
// more than max_count + 1 of them surely has too many labels and is not
// walked day by day.
constexpr int64_t kLongestDayS = 25LL * 3600LL;
constexpr int64_t kLongestMonthS = 31LL * kLongestDayS;
constexpr int64_t kLongestYearS = 366LL * kLongestDayS;

enum class Collect : uint8_t { Fits, TooMany, Failed };

// The first period of `unit` holding `first`.
bool firstPeriod(int64_t first, SpanUnit unit, Date &out) {
    tm local{};
    if (!LocalDate::localtimeInto(static_cast<time_t>(first), local)) return false;
    out = Date{local.tm_year + kTmYearBase, local.tm_mon + 1, local.tm_mday};
    if (unit != SpanUnit::Day) out.day = 1;
    if (unit == SpanUnit::Year) out.month = 1;
    return true;
}

Date nextPeriod(Date d, SpanUnit unit) {
    switch (unit) {
        case SpanUnit::Day: ++d.day; break;
        case SpanUnit::Month: ++d.month; break;
        case SpanUnit::Year: ++d.year; break;
    }
    return d;
}

bool aligned(const Date &d, const SpanStep &step) {
    int64_t n = 0;
    switch (step.unit) {
        case SpanUnit::Day: n = civilDayNumber(d); break;
        case SpanUnit::Month: n = static_cast<int64_t>(d.year) * 12 + (d.month - 1); break;
        case SpanUnit::Year: n = d.year; break;
    }
    return ((n % step.every) + step.every) % step.every == 0;
}

Collect collect(int64_t first, int64_t last, const SpanStep &step, uint8_t max_count, SpanTick *out,
                uint8_t &count) {
    const int64_t longest = step.unit == SpanUnit::Day ? kLongestDayS
                            : step.unit == SpanUnit::Month ? kLongestMonthS
                                                           : kLongestYearS;
    if ((last - first) / (longest * step.every) > static_cast<int64_t>(max_count) + 1) return Collect::TooMany;
    Date d;
    if (!firstPeriod(first, step.unit, d)) return Collect::Failed;
    count = 0;
    for (;;) {
        int64_t start = 0;
        int64_t end = 0;
        Date here;
        Date after;
        if (!localDayStart(d, start, here) || !localDayStart(nextPeriod(here, step.unit), end, after) ||
            end <= start) {
            return Collect::Failed;
        }
        if (start > last) return Collect::Fits;
        const int64_t middle = start + (end - start) / 2;
        if (middle >= first && middle <= last && aligned(here, step)) {
            if (count == max_count) return Collect::TooMany;
            out[count].unit = step.unit;
            out[count].year = here.year;
            out[count].month = here.month;
            out[count].day = here.day;
            out[count].at = middle;
            ++count;
        }
        d = after;
    }
}

} // namespace

Navigator make(int32_t oldest, int32_t latest, int32_t current) {
    Navigator nav;
    nav.latest = latest;
    nav.oldest = oldest > latest ? latest : oldest;
    nav.current = current < nav.oldest ? nav.oldest : (current > nav.latest ? nav.latest : current);
    return nav;
}

bool canStep(const Navigator &nav, Step step) {
    return step == Step::Back ? nav.current > nav.oldest : nav.current < nav.latest;
}

bool step(Navigator &nav, Step step) {
    if (!canStep(nav, step)) return false;
    nav.current += step == Step::Back ? -1 : 1;
    return true;
}

bool clockTrusted(time_t epoch) { return epoch > static_cast<time_t>(Config::TIME_VALID_EPOCH); }

bool rollingWindow(Rolling kind, time_t now, int32_t period, Window &out) {
    if (period > 0 || (kind == Rolling::Year && period < -kMaxYearsBack)) return false;
    Date today;
    if (!todayAt(now, today)) return false;
    const int64_t back = -static_cast<int64_t>(period);
    const Date last = civilDate(lastDayOf(kind, today, back));
    // The window starts the day after the end of the window before it.
    const Date first = civilDate(lastDayOf(kind, today, back + 1) + 1);
    int64_t start = 0;
    int64_t end = 0;
    Date normalised;
    if (!localDayStart(first, start, normalised) ||
        !localDayStart(Date{last.year, last.month, last.day + 1}, end, normalised) || !inEpochRange(start) ||
        !inEpochRange(end) || end <= start) {
        return false;
    }
    out.start = static_cast<uint32_t>(start);
    out.end = static_cast<uint32_t>(end);
    out.first_day = dayKeyOf(first);
    out.last_day = dayKeyOf(last);
    return true;
}

bool oldestPeriod(Rolling kind, time_t now, uint32_t first_day, int32_t &oldest) {
    Date today;
    Date first;
    if (!todayAt(now, today) || !dateOfDayKey(first_day, first)) return false;
    const int64_t first_number = civilDayNumber(first);
    int64_t back = 0;
    if (kind == Rolling::Month) {
        // Window `back` holds first_day or a later day while its last day is
        // not before first_day.
        const int64_t behind = civilDayNumber(today) - first_number;
        back = behind > 0 ? behind / kMonthWindowDays : 0;
    } else {
        while (back < kMaxYearsBack && lastDayOf(kind, today, back + 1) >= first_number) ++back;
    }
    oldest = -static_cast<int32_t>(back);
    return true;
}

bool spanTicks(int64_t first, int64_t last, uint8_t max_count, SpanTick *out, uint8_t &count) {
    if (!out || max_count == 0 || max_count > kMaxSpanTicks || first > last) return false;
    for (const SpanStep &step : kSpanSteps) {
        switch (collect(first, last, step, max_count, out, count)) {
            case Collect::Fits: return true;
            case Collect::TooMany: continue;
            case Collect::Failed: return false;
        }
    }
    return false;
}

bool formatSpanTick(const SpanTick &tick, char *out, size_t len) {
    if (!out || len == 0) return false;
    int written = 0;
    switch (tick.unit) {
        case SpanUnit::Day:
            written = snprintf(out, len, "%02d-%02d", static_cast<int>(tick.month), static_cast<int>(tick.day));
            break;
        case SpanUnit::Month:
            written = snprintf(out, len, "%04d-%02d", static_cast<int>(tick.year), static_cast<int>(tick.month));
            break;
        case SpanUnit::Year:
            written = snprintf(out, len, "%04d", static_cast<int>(tick.year));
            break;
    }
    return written > 0 && static_cast<size_t>(written) < len;
}

bool monthWindowTicks(int64_t first, int64_t last, uint8_t max_count, SpanTick *out, uint8_t &count) {
    if (!out || max_count == 0 || max_count > kMaxSpanTicks || first > last) return false;
    tm local{};
    if (!LocalDate::localtimeInto(static_cast<time_t>(last), local)) return false;
    const int64_t last_number = civilDayNumber(Date{local.tm_year + kTmYearBase, local.tm_mon + 1, local.tm_mday});
    // Counted back from the last day, then put oldest first.
    SpanTick found[kMaxSpanTicks];
    uint8_t found_count = 0;
    for (int64_t number = last_number;; number -= kMonthTickDayStep) {
        const Date day = civilDate(number);
        int64_t middle = 0;
        if (!dayMiddle(day, middle)) return false;
        if (middle < first) break;
        if (middle > last) continue; // the last day's middle is after `last`
        if (found_count == max_count) return false;
        found[found_count].unit = SpanUnit::Day;
        found[found_count].year = day.year;
        found[found_count].month = day.month;
        found[found_count].day = day.day;
        found[found_count].at = middle;
        ++found_count;
    }
    for (uint8_t i = 0; i < found_count; ++i) out[i] = found[found_count - 1U - i];
    count = found_count;
    return true;
}

bool yearWindowTicks(int64_t first, int64_t last, uint8_t max_count, SpanTick *out, uint8_t &count) {
    if (!out || max_count == 0 || max_count > kMaxSpanTicks || first > last) return false;
    return collect(first, last, SpanStep{SpanUnit::Month, kYearTickMonthStep}, max_count, out, count) ==
           Collect::Fits;
}

bool fillTemplate(const char *title_template, const Token *tokens, size_t token_count, char *out, size_t len) {
    constexpr size_t kMaxTokens = 4;
    if (!title_template || !tokens || token_count == 0 || token_count > kMaxTokens || !out || len == 0) return false;
    const char *at[kMaxTokens] = {};
    for (size_t t = 0; t < token_count; ++t) {
        if (!tokens[t].name || !tokens[t].text || !findOnce(title_template, tokens[t].name, at[t])) return false;
    }
    size_t used = 0;
    const char *p = title_template;
    while (*p) {
        const char *piece = p;
        size_t piece_len = 1;
        size_t skip = 1;
        for (size_t t = 0; t < token_count; ++t) {
            if (p == at[t]) {
                piece = tokens[t].text;
                piece_len = strlen(piece);
                skip = strlen(tokens[t].name);
                break;
            }
        }
        if (used + piece_len >= len) return false;
        memcpy(out + used, piece, piece_len);
        used += piece_len;
        p += skip;
    }
    out[used] = '\0';
    return true;
}

namespace {

// One end of a window's title (formatWindowTitle).
bool formatWindowDay(Rolling kind, const Date &d, const char *day_template, const char *month_template,
                     const char *(*month_name)(int month), char *out, size_t len) {
    const char *name = month_name(d.month);
    if (!name) return false;
    char number[12] = {};
    if (kind == Rolling::Month) {
        snprintf(number, sizeof(number), "%d", static_cast<int>(d.day));
        const Token tokens[] = {{kMonthToken, name}, {kDayToken, number}};
        return fillTemplate(day_template, tokens, 2, out, len);
    }
    snprintf(number, sizeof(number), "%ld", static_cast<long>(d.year));
    const Token tokens[] = {{kMonthToken, name}, {kYearToken, number}};
    return fillTemplate(month_template, tokens, 2, out, len);
}

} // namespace

bool formatWindowEnds(Rolling kind, const Window &window, const char *day_template, const char *month_template,
                      const char *(*month_name)(int month), char *from, size_t from_len, char *to, size_t to_len) {
    Date first;
    Date last;
    if (!month_name || !from || from_len == 0 || !to || to_len == 0 || !dateOfDayKey(window.first_day, first) ||
        !dateOfDayKey(window.last_day, last)) {
        return false;
    }
    return formatWindowDay(kind, first, day_template, month_template, month_name, from, from_len) &&
           formatWindowDay(kind, last, day_template, month_template, month_name, to, to_len);
}

bool formatWindowTitle(Rolling kind, const Window &window, const char *day_template, const char *month_template,
                       const char *(*month_name)(int month), char *out, size_t len) {
    if (!out || len == 0) return false;
    char from[kWindowEndCapacity] = {};
    char to[kWindowEndCapacity] = {};
    if (!formatWindowEnds(kind, window, day_template, month_template, month_name, from, sizeof(from), to,
                          sizeof(to))) {
        return false;
    }
    const int written = snprintf(out, len, "%s %s %s", from, kTitleDash, to);
    return written > 0 && static_cast<size_t>(written) < len;
}

} // namespace ChartPeriod
