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
// the SD reads and the grids behind the device's Month view, shared by the
// device screen and the web dashboard's /api/charts/long, so both show the
// same points from the same records.
namespace LongChartLoad {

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

// [start, end) of local month `month_index` (ChartPeriod), false without one.
bool monthSpan(int32_t month_index, uint32_t &start, uint32_t &end);

// The months that can be shown, on this month: back to the month of the first
// record (this month alone before any), forward to this month. False when the
// clock is not set.
bool monthNavigator(const LongHistory &history, time_t now, ChartPeriod::Navigator &out);

// The Month view of `month_index`: a line of one point per three hours from
// the hourly records, over a band of one step per local day from the daily
// records. `out` is changed only when the result is Ready.
Status loadMonth(const LongHistory &history, LongHistory::ChartCaller caller, int32_t month_index,
                 const Metric &metric, Chart &out);

} // namespace LongChartLoad
