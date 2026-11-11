// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/ChartPeriod.h"

#include <stdio.h>
#include <string.h>

#include "config/AppConfig.h"
#include "core/LocalDate.h"

namespace ChartPeriod {
namespace {

constexpr const char *kMonthToken = "{month}";
constexpr const char *kYearToken = "{year}";
constexpr int32_t kTmYearBase = 1900;

// Local midnight on day 1 of `month` (1..12) of `year`, in UTC seconds.
bool localMonthStart(int32_t year, int32_t month, uint32_t &out) {
    tm local{};
    local.tm_year = year - kTmYearBase;
    local.tm_mon = month - 1;
    local.tm_mday = 1;
    local.tm_isdst = -1; // let the zone rules decide
    const time_t epoch = mktime(&local);
    if (epoch == static_cast<time_t>(-1) || epoch <= 0 || static_cast<uint64_t>(epoch) > UINT32_MAX) return false;
    out = static_cast<uint32_t>(epoch);
    return true;
}

bool trustedLocal(time_t epoch, tm &out) {
    return epoch > static_cast<time_t>(Config::TIME_VALID_EPOCH) && LocalDate::localtimeInto(epoch, out);
}

bool findOnce(const char *text, const char *token, const char *&at) {
    at = strstr(text, token);
    return at && !strstr(at + strlen(token), token);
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
    local.tm_isdst = -1;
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

bool localMonthBounds(int32_t month_index, uint32_t &start, uint32_t &end) {
    return localMonthStart(monthYear(month_index), monthOfYear(month_index), start) &&
           localMonthStart(monthYear(month_index + 1), monthOfYear(month_index + 1), end) && end > start;
}

bool localYearBounds(int32_t year, uint32_t &start, uint32_t &end) {
    return localMonthStart(year, 1, start) && localMonthStart(year + 1, 1, end) && end > start;
}

bool localMonthIndexAt(time_t epoch, int32_t &month_index) {
    tm local{};
    if (!trustedLocal(epoch, local)) return false;
    month_index = monthIndex(local.tm_year + kTmYearBase, local.tm_mon + 1);
    return true;
}

bool localYearAt(time_t epoch, int32_t &year) {
    tm local{};
    if (!trustedLocal(epoch, local)) return false;
    year = local.tm_year + kTmYearBase;
    return true;
}

bool yearMonthTicks(int32_t year, MonthTick (&out)[kYearTickCount]) {
    for (uint8_t i = 0; i < kYearTickCount; ++i) {
        const int32_t month = 1 + static_cast<int32_t>(i) * kYearTickMonthStep;
        uint32_t start = 0;
        uint32_t end = 0;
        if (!localMonthBounds(monthIndex(year, month), start, end)) return false;
        out[i].month = month;
        out[i].at = static_cast<int64_t>(start) + (static_cast<int64_t>(end) - static_cast<int64_t>(start)) / 2;
    }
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

bool formatTitle(const char *title_template, const char *month_name, int32_t year, char *out, size_t len) {
    if (!title_template || !month_name || !out || len == 0) return false;
    const char *month_at = nullptr;
    const char *year_at = nullptr;
    if (!findOnce(title_template, kMonthToken, month_at) || !findOnce(title_template, kYearToken, year_at)) {
        return false;
    }
    char year_text[12] = {};
    snprintf(year_text, sizeof(year_text), "%ld", static_cast<long>(year));
    size_t used = 0;
    const char *p = title_template;
    while (*p) {
        const char *piece = nullptr;
        size_t skip = 1;
        if (p == month_at) {
            piece = month_name;
            skip = strlen(kMonthToken);
        } else if (p == year_at) {
            piece = year_text;
            skip = strlen(kYearToken);
        }
        const size_t piece_len = piece ? strlen(piece) : 1;
        if (used + piece_len >= len) return false;
        memcpy(out + used, piece ? piece : p, piece_len);
        used += piece_len;
        p += skip;
    }
    out[used] = '\0';
    return true;
}

} // namespace ChartPeriod
