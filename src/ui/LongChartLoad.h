// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdint.h>
#include <time.h>

#include <vector>

#include "modules/LongHistory.h"
#include "ui/ChartPeriod.h"
#include "ui/ChartPlot.h"
#include "ui/LongChartSeries.h"

// Reads one long chart (docs/CHARTS_HISTORY.md) from the long-term history:
// the SD reads and the grids behind the device's long chart views, shared by
// the device screen and the web dashboard's /api/charts/long, so both show
// the same points from the same records.
namespace LongChartLoad {

// The long views.
enum class Range : uint8_t { Month, Year, Lifetime };
constexpr size_t kRangeCount = 3;

enum class Status : uint8_t {
    Ready,
    HistoryOff, // the history log is off
    NoCard,     // the log is on but the SD card is not ready
    Busy,       // a web operation holds the history; try again later
    Unreadable, // the files could not be read (logged)
};

// One chart in storage units: the line, and the band with the time each band
// slot's records cover (LongChartSeries::Span).
struct Chart {
    LongChartSeries::Grid line_grid{};
    LongChartSeries::Grid band_grid{};
    std::vector<ChartPlot::Sample> line;
    std::vector<ChartPlot::Sample> band;
    std::vector<LongChartSeries::Span> band_spans;
};

// The metric whose records are read; for the optional gas sensor only the
// records of the sensor `source` count (check_source).
struct Metric {
    int id = 0; // ChartsHistory metric id
    bool check_source = false;
    uint8_t source = 0;
};

// The view's name for the log and the web ("month", "year", "lifetime").
const char *name(Range range);

// Month and Year show one calendar period at a time, stepped with ‹ ›;
// Lifetime has a single period, 0: everything recorded.
bool hasPeriods(Range range);

// The periods that can be shown, at `now`: back to the period of the first
// record (the current one alone before any), forward to the current one.
// `first` is the UTC start of the oldest record (`now` before any) for
// Lifetime, and 0 for the others. False when the clock is not set.
bool navigator(Range range, const LongHistory &history, time_t now, ChartPeriod::Navigator &nav, uint32_t &first);

// [start, end) and slot sizes of period `period` of a view (a month index or
// a year, ChartPeriod; Lifetime: from `first` to `now`), false without one.
bool layout(Range range, int32_t period, uint32_t first, time_t now, LongChartSeries::Layout &out);

// One period of a view, laid out by layout(). Month: a line of one point per
// three hours from the hourly records over a band of one step per local day
// from the daily records. Year: line and band of one point per day from the
// daily records. Lifetime: line and band from the week ladder (LifetimeChart).
// `out` is changed only when the result is Ready.
Status load(Range range, const LongHistory &history, LongHistory::ChartCaller caller,
            const LongChartSeries::Layout &layout, const Metric &metric, Chart &out);

} // namespace LongChartLoad
