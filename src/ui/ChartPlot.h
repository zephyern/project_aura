// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <math.h>
#include <stddef.h>
#include <stdint.h>

#include "ui/ChartBand.h"

// Turns history samples into what a sensor chart draws (docs/CHARTS_HISTORY.md):
// the line's chart values, the band's points and the statistics the axis and
// the MIN/NOW/MAX badges use. One place for the conversion, the point scale
// and the "must not be negative" rule, so the line and the band always agree.
namespace ChartPlot {

// One history value in storage units (°C, hPa, ...). `low`/`high` are the
// smallest and largest reading inside the sample's interval; `has_range` says
// they are known (a legacy snapshot has a mean but no range).
struct Sample {
    bool valid = false;
    bool has_range = false;
    float mean = 0.0f;
    float low = 0.0f;
    float high = 0.0f;
};

// Storage value -> display value (°C/°F, hPa/inHg, ...). nullptr: unchanged.
using Transform = float (*)(float value, const void *context);

struct Options {
    Transform transform = nullptr;
    const void *context = nullptr;
    float point_scale = 1.0f;          // display value -> chart value (x10 for one decimal)
    bool require_non_negative = false; // negative display values are not drawn
};

struct Stats {
    bool has_values = false; // the line has at least one value
    float min_value = 0.0f;  // of the line (MIN badge)
    float max_value = 0.0f;  // of the line (MAX badge)
    float latest_value = NAN; // newest line value; NAN without one
    // What the axis must show: the line, widened by the band when the band
    // widens the scale (BandScale::Widens); the line alone otherwise.
    float scale_min = 0.0f;
    float scale_max = 0.0f;
};

// Fills `line[count]` with chart values (ChartBand::kNoValue where a sample is
// missing, not finite or filtered out) and returns the line statistics.
Stats plotLine(const Sample *samples, size_t count, const Options &options, int32_t *line);

// Whether a band widens the scale. The five-minute charts (1h/3h/24h) widen
// it, so their band is never cut off; the long charts (Month, Year, All) fit
// the line alone, so a day's short spike cannot squash the line, and the band
// is clipped at the plot's edges (ChartBand::yFor). Daniel's call, Dec 29,
// 2026 (docs/CHARTS_HISTORY.md, "Scale of the long charts").
enum class BandScale : uint8_t { Widens, LineOnly };

// Fills `band[count]`: sample i gets pos = pos_first + i * pos_step and its
// low/high as chart values, or a gap when it has no range or under the same
// rules as the line (both ends must pass). With BandScale::Widens it widens
// stats.scale_min/scale_max by the band's extent; with LineOnly it leaves
// them as they are.
void plotBand(const Sample *samples, size_t count, int64_t pos_first, int64_t pos_step, const Options &options,
              BandScale scale, ChartBand::Point *band, Stats &stats);

// The value span one Y axis must cover when it carries several lines (the
// temperature chart with its outdoor line, docs/WEATHER.md): each line that
// has values widens it by its own scale (Stats::scale_min/scale_max: the
// line, plus its band where the band widens the scale); a line without values
// leaves it unchanged.
struct Span {
    bool valid = false; // at least one line had values
    float min = 0.0f;
    float max = 0.0f;
};
void widenSpan(Span &span, bool has_values, float scale_min, float scale_max);

} // namespace ChartPlot
