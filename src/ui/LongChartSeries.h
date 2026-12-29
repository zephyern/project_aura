// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stddef.h>
#include <stdint.h>

#include <vector>

#include "core/PsramAlloc.h"

#include "modules/HistoryAggregate.h"
#include "modules/QuarterHourRow.h"
#include "ui/ChartPlot.h"

// Puts long-term history records (hourly, daily or week-ladder summaries) on
// a regular grid of chart slots (docs/CHARTS_HISTORY.md). A record belongs to
// the slot holding its middle; several records in one slot are combined
// exactly (HistoryAggregates::combine), so a 3-hour slot is the true 3-hour
// mean, low and high. Slots without a record stay gaps.
namespace LongChartSeries {

// The Month view: a line of one point per three hours, fed by the hourly
// records, over a band of one flat step per local day, fed by the daily records.
// A local day is 23 to 25 hours, but a daily record goes to the 24-hour slot
// holding its middle, which a daylight saving shift of one hour cannot move
// out of its slot.
constexpr uint32_t kMonthLineSlotSeconds = 3U * 60U * 60U;
constexpr uint32_t kMonthBandSlotSeconds = 24U * 60U * 60U;

// What one long chart load covers: [start, end), the slot sizes of the line
// and the band, and the week-ladder level read for the band (Lifetime only).
struct Layout {
    uint32_t start = 0;
    uint32_t end = 0;
    uint32_t line_slot_seconds = 0;
    uint32_t band_slot_seconds = 0;
    uint32_t band_weeks = 0;
};

struct Grid {
    uint32_t first_start = 0;  // UTC start of slot 0
    uint32_t slot_seconds = 0;
    uint32_t slot_count = 0;
};

// Slots needed to cover [start, end) in slots of `slot_seconds` (the last may
// be partial). 0 for an empty range.
uint32_t slotsCovering(uint32_t start, uint32_t end, uint32_t slot_seconds);

// UTC middle of slot `slot`, the position the chart uses for it.
int64_t slotMiddle(const Grid &grid, uint32_t slot);

enum class AddResult : uint8_t {
    Added,
    Empty,          // no samples for the metric: nothing to add
    Outside,        // the record's middle is not on the grid
    WrongSource,    // another optional gas sensor than the one on show
    SourceMismatch, // combine refused (cannot happen after the source check)
    CountOverflow,
    BadRecord,      // end not after start
};

// The time a slot's records cover: from the earliest start to the latest end
// of the records combined into it; valid is false for an empty slot. A Month
// band slot holds one daily record, so its span is that local day from
// midnight to midnight (23 to 25 hours across a daylight saving change).
struct Span {
    bool valid = false;
    uint32_t start = 0;
    uint32_t end = 0;
};

class Builder {
public:
    // False for a grid with no slots or zero-length slots.
    bool reset(const Grid &grid, bool check_source, uint8_t source);
    AddResult add(uint32_t start, uint32_t end, const HistoryAggregate &aggregate);
    const Grid &grid() const { return grid_; }
    // One sample per slot in storage units (has_range always true).
    void samples(std::vector<ChartPlot::Sample> &out) const;
    void samples(PsramAlloc::Vector<ChartPlot::Sample> &out) const;
    // One span per slot, in the order of samples().
    void spans(std::vector<Span> &out) const;

private:
    Grid grid_{};
    bool check_source_ = false;
    uint8_t source_ = 0;
    // In PSRAM: a Year grid is 365 slots of both (docs/MEMORY.md).
    PsramAlloc::Vector<HistoryAggregate> slots_;
    PsramAlloc::Vector<Span> spans_;
    void fillSamples(ChartPlot::Sample *out) const;
};

// The Month band, drawn in day-wide steps: every slot with a range becomes two
// band points with the same low/high, at its span's start and end, so the
// band is flat over the whole local day, steps at midnight and runs on to the
// chart's edges (ChartBand cuts it at the first and last column). Each 3-hour
// line point of a day lies inside that day's low/high, so it stays inside the
// band. `out` gets 2 x count points; a slot without a range gives two gap
// points of no width at the previous step's end. Conversion and filtering
// are ChartPlot::plotBand's; like every long chart's band it leaves the scale
// to the line (ChartPlot::BandScale::LineOnly).
void plotStepBand(const ChartPlot::Sample *samples, const Span *spans, size_t count,
                  const ChartPlot::Options &options, std::vector<ChartBand::Point> &out, ChartPlot::Stats &stats);

// Hands the records of one long-term history chart read to the builders it
// names (a LongHistory::ChartRecordFn with a Feed as context). One read may
// feed both the line and the band (Year), or each grid may have a read of
// its own (Month: hourly records feed the line, daily records the band); a
// null builder is left out.
struct Feed {
    Builder *line = nullptr;
    Builder *band = nullptr;
    int metric = 0;         // ChartsHistory metric id
    uint32_t refused = 0;   // records a builder refused as invalid
};
void feedRecord(const QuarterHourRow::SpanRow &row, void *feed);

// The same for several metrics at once, one line builder each (the
// multi-sensor chart, LongChartLoad::loadLines): lines[i] gets metrics[i],
// so one read of the files draws every line.
struct MultiFeed {
    Builder *lines = nullptr;
    const int *metrics = nullptr; // ChartsHistory metric ids, `count` of them
    size_t count = 0;
    uint32_t refused = 0;
};
void feedRecords(const QuarterHourRow::SpanRow &row, void *feed);

} // namespace LongChartSeries
