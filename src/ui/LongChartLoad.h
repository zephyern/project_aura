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
enum class Range : uint8_t { Month, Year };
constexpr size_t kRangeCount = 2;

enum class Status : uint8_t {
    Ready,
    HistoryOff, // the history log is off
    NoCard,     // the log is on but the SD card is not ready
    Busy,       // a web operation holds the history; try again later
    Unreadable, // the files could not be read, or the period has no time span (logged)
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

// The view's name for the log and the web ("month", "year").
const char *name(Range range);

// The line's slot length of a view.
uint32_t lineSlotSeconds(Range range);

// [start, end) of period `period` of a view (a month index or a year,
// ChartPeriod), false without one.
bool span(Range range, int32_t period, uint32_t &start, uint32_t &end);

// The periods that can be shown, at `now`: back to the period of the first
// record (the current one alone before any), forward to the current one.
// False when the clock is not set.
bool navigator(Range range, const LongHistory &history, time_t now, ChartPeriod::Navigator &out);

// One period of a view. Month: a line of one point per three hours from the
// hourly records over a band of one step per local day from the daily records.
// Year: line and band of one point per day from the daily records. `out` is
// changed only when the result is Ready.
Status load(Range range, const LongHistory &history, LongHistory::ChartCaller caller, int32_t period,
            const Metric &metric, Chart &out);

} // namespace LongChartLoad
