// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/LongChartSeries.h"

namespace LongChartSeries {

uint32_t slotsCovering(uint32_t start, uint32_t end, uint32_t slot_seconds) {
    if (end <= start || slot_seconds == 0) return 0;
    const uint32_t span = end - start;
    return span / slot_seconds + (span % slot_seconds != 0 ? 1U : 0U);
}

int64_t slotMiddle(const Grid &grid, uint32_t slot) {
    return static_cast<int64_t>(grid.first_start) + static_cast<int64_t>(slot) * grid.slot_seconds +
           grid.slot_seconds / 2;
}

bool Builder::reset(const Grid &grid, bool check_source, uint8_t source) {
    slots_.clear();
    if (grid.slot_count == 0 || grid.slot_seconds == 0) return false;
    grid_ = grid;
    check_source_ = check_source;
    source_ = source;
    slots_.assign(grid.slot_count, HistoryAggregate{});
    spans_.assign(grid.slot_count, Span{});
    return true;
}

AddResult Builder::add(uint32_t start, uint32_t end, const HistoryAggregate &aggregate) {
    if (end <= start) return AddResult::BadRecord;
    if (aggregate.empty()) return AddResult::Empty;
    if (check_source_ && aggregate.source != source_) return AddResult::WrongSource;
    const uint32_t middle = start + (end - start) / 2;
    if (slots_.empty() || middle < grid_.first_start) return AddResult::Outside;
    const uint32_t slot = (middle - grid_.first_start) / grid_.slot_seconds;
    if (slot >= grid_.slot_count) return AddResult::Outside;
    switch (HistoryAggregates::combine(slots_[slot], aggregate)) {
        case HistoryCombineResult::Combined: {
            Span &span = spans_[slot];
            if (!span.valid || start < span.start) span.start = start;
            if (!span.valid || end > span.end) span.end = end;
            span.valid = true;
            return AddResult::Added;
        }
        case HistoryCombineResult::SourceMismatch:
            return AddResult::SourceMismatch;
        case HistoryCombineResult::CountOverflow:
            return AddResult::CountOverflow;
    }
    return AddResult::BadRecord;
}

void Builder::samples(std::vector<ChartPlot::Sample> &out) const {
    out.assign(slots_.size(), ChartPlot::Sample{});
    fillSamples(out.data());
}

void Builder::samples(PsramAlloc::Vector<ChartPlot::Sample> &out) const {
    out.assign(slots_.size(), ChartPlot::Sample{});
    fillSamples(out.data());
}

void Builder::fillSamples(ChartPlot::Sample *out) const {
    for (size_t i = 0; i < slots_.size(); ++i) {
        const HistoryAggregate &a = slots_[i];
        if (a.empty()) continue;
        ChartPlot::Sample &s = out[i];
        s.valid = true;
        s.has_range = true;
        s.mean = static_cast<float>(a.mean());
        s.low = a.min;
        s.high = a.max;
    }
}

void Builder::spans(std::vector<Span> &out) const {
    out.assign(spans_.begin(), spans_.end());
}

void plotStepBand(const ChartPlot::Sample *samples, const Span *spans, size_t count,
                  const ChartPlot::Options &options, std::vector<ChartBand::Point> &out, ChartPlot::Stats &stats) {
    std::vector<ChartBand::Point> values(count);
    ChartPlot::plotBand(samples, count, 0, 1, options, ChartPlot::BandScale::LineOnly, values.data(), stats);
    out.assign(2 * count, ChartBand::Point{});
    auto drawn = [&](size_t i) { return values[i].low != ChartBand::kNoValue && spans[i].valid; };
    // Gap points sit where the band last ended (before the first step: where
    // it starts), so positions never go back.
    int64_t pos = 0;
    for (size_t i = 0; i < count; ++i) {
        if (drawn(i)) {
            pos = spans[i].start;
            break;
        }
    }
    for (size_t i = 0; i < count; ++i) {
        ChartBand::Point &from = out[2 * i];
        ChartBand::Point &to = out[2 * i + 1];
        if (!drawn(i)) {
            from.pos = pos;
            to.pos = pos;
            continue;
        }
        from.pos = spans[i].start;
        to.pos = spans[i].end;
        from.low = to.low = values[i].low;
        from.high = to.high = values[i].high;
        pos = to.pos;
    }
}

namespace {

bool refused(AddResult result) {
    return result == AddResult::SourceMismatch || result == AddResult::CountOverflow ||
           result == AddResult::BadRecord;
}

} // namespace

void feedRecord(const QuarterHourRow::SpanRow &row, void *context) {
    Feed &feed = *static_cast<Feed *>(context);
    const HistoryAggregate &aggregate = row.metrics[feed.metric];
    Builder *builders[] = {feed.line, feed.band};
    for (Builder *builder : builders) {
        if (builder && refused(builder->add(row.start_epoch, row.end_epoch, aggregate))) ++feed.refused;
    }
}

void feedRecords(const QuarterHourRow::SpanRow &row, void *context) {
    MultiFeed &feed = *static_cast<MultiFeed *>(context);
    for (size_t i = 0; i < feed.count; ++i) {
        if (refused(feed.lines[i].add(row.start_epoch, row.end_epoch, row.metrics[feed.metrics[i]]))) ++feed.refused;
    }
}

} // namespace LongChartSeries
