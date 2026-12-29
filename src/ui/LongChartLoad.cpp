// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/LongChartLoad.h"

#include "core/Logger.h"
#include "modules/HourlySummary.h"
#include "modules/WeeklySummary.h"
#include "ui/LifetimeChart.h"

namespace LongChartLoad {

namespace {

constexpr const char *kTag = "Charts";
// Year view: one point per day for both. A local day is 23-25 hours, but a
// daily record goes to the slot holding its middle, which a daylight saving
// shift of one hour cannot move out of its 24-hour slot.
constexpr uint32_t kYearSlotSeconds = 24U * HourlySummary::kHourSeconds;

bool rollingLayout(ChartPeriod::Rolling kind, int32_t period, time_t now, LongChartSeries::Layout &out) {
    ChartPeriod::Window window;
    if (!ChartPeriod::rollingWindow(kind, now, period, window)) return false;
    out.start = window.start;
    out.end = window.end;
    return true;
}

bool monthLayout(int32_t period, uint32_t, time_t now, LongChartSeries::Layout &out) {
    out.line_slot_seconds = LongChartSeries::kMonthLineSlotSeconds;
    out.band_slot_seconds = LongChartSeries::kMonthBandSlotSeconds;
    return rollingLayout(ChartPeriod::Rolling::Month, period, now, out);
}

bool yearLayout(int32_t period, uint32_t, time_t now, LongChartSeries::Layout &out) {
    out.line_slot_seconds = kYearSlotSeconds;
    out.band_slot_seconds = kYearSlotSeconds;
    return rollingLayout(ChartPeriod::Rolling::Year, period, now, out);
}

bool lifetimeLayout(int32_t, uint32_t first, time_t now, LongChartSeries::Layout &out) {
    LifetimeChart::Levels levels;
    if (now < 0 || !LifetimeChart::chooseLevels(first, static_cast<uint32_t>(now), levels)) return false;
    out.start = levels.start;
    out.end = levels.end;
    out.line_slot_seconds = levels.line_weeks * WeeklySummary::kWeekSeconds;
    out.band_slot_seconds = levels.band_weeks * WeeklySummary::kWeekSeconds;
    out.band_weeks = levels.band_weeks;
    return true;
}

using ReadFn = LongHistory::ChartRead (*)(const LongHistory &history, LongHistory::ChartCaller caller,
                                          const LongChartSeries::Layout &layout, LongHistory::ChartRecordFn fn,
                                          void *context);

LongHistory::ChartRead readHourly(const LongHistory &history, LongHistory::ChartCaller caller,
                                  const LongChartSeries::Layout &l, LongHistory::ChartRecordFn fn, void *ctx) {
    return history.hourlyChart(caller, l.start, l.end, fn, ctx);
}

LongHistory::ChartRead readDaily(const LongHistory &history, LongHistory::ChartCaller caller,
                                 const LongChartSeries::Layout &l, LongHistory::ChartRecordFn fn, void *ctx) {
    return history.dailyChart(caller, l.start, l.end, fn, ctx);
}

// The band level's records feed both grids: two of them combine exactly into
// one line slot, so the coarser ladder file is not needed.
LongHistory::ChartRead readWeekly(const LongHistory &history, LongHistory::ChartCaller caller,
                                  const LongChartSeries::Layout &l, LongHistory::ChartRecordFn fn, void *ctx) {
    return history.weeklyChart(caller, l.band_weeks, l.start, l.end, fn, ctx);
}

struct Spec {
    const char *name;
    bool (*layout)(int32_t period, uint32_t first, time_t now, LongChartSeries::Layout &out);
    // The read for the line, and for the band too unless band_read is set.
    ReadFn read;
    // The band's own read (Month: the daily records), or nullptr.
    ReadFn band_read;
    // The rolling window of Month and Year; nullptr for Lifetime, which has
    // a single period (hasPeriods).
    const ChartPeriod::Rolling *rolling;
};

constexpr ChartPeriod::Rolling kMonthWindow = ChartPeriod::Rolling::Month;
constexpr ChartPeriod::Rolling kYearWindow = ChartPeriod::Rolling::Year;

// Indexed by Range.
const Spec kSpecs[kRangeCount] = {
    {"month", &monthLayout, &readHourly, &readDaily, &kMonthWindow},
    {"year", &yearLayout, &readDaily, nullptr, &kYearWindow},
    {"lifetime", &lifetimeLayout, &readWeekly, nullptr, nullptr},
};

const Spec &specOf(Range range) { return kSpecs[static_cast<size_t>(range)]; }

} // namespace

const char *name(Range range) { return specOf(range).name; }

bool hasPeriods(Range range) { return specOf(range).rolling != nullptr; }

bool navigator(Range range, const LongHistory &history, time_t now, ChartPeriod::Navigator &nav, uint32_t &first) {
    const Spec &spec = specOf(range);
    if (!ChartPeriod::clockTrusted(now)) return false;
    first = 0;
    if (!spec.rolling) {
        // No periods: the chart runs from the oldest record (or from now
        // when nothing is recorded yet) to the present.
        uint32_t start = 0;
        first = history.firstRecordStart(start) ? start : static_cast<uint32_t>(now);
        nav = ChartPeriod::make(0, 0, 0);
        return true;
    }
    int32_t oldest = 0;
    uint32_t first_day = 0;
    if (history.firstDayKey(first_day) && !ChartPeriod::oldestPeriod(*spec.rolling, now, first_day, oldest)) {
        LOGE(kTag, "first day %lu of the history is not a date", static_cast<unsigned long>(first_day));
        return false;
    }
    nav = ChartPeriod::make(oldest, 0, 0);
    return true;
}

bool window(Range range, int32_t period, time_t now, ChartPeriod::Window &out) {
    const Spec &spec = specOf(range);
    return spec.rolling && ChartPeriod::rollingWindow(*spec.rolling, now, period, out);
}

bool layout(Range range, int32_t period, uint32_t first, time_t now, LongChartSeries::Layout &out) {
    out = LongChartSeries::Layout{};
    return specOf(range).layout(period, first, now, out);
}

Status load(Range range, const LongHistory &history, LongHistory::ChartCaller caller,
            const LongChartSeries::Layout &layout, const Metric &metric, Chart &out) {
    const Spec &spec = specOf(range);
    const uint32_t start = layout.start;
    const uint32_t end = layout.end;
    const LongChartSeries::Grid line_grid{start, layout.line_slot_seconds,
                                          LongChartSeries::slotsCovering(start, end, layout.line_slot_seconds)};
    const LongChartSeries::Grid band_grid{start, layout.band_slot_seconds,
                                          LongChartSeries::slotsCovering(start, end, layout.band_slot_seconds)};
    LongChartSeries::Builder line;
    LongChartSeries::Builder band;
    if (!line.reset(line_grid, metric.check_source, metric.source) ||
        !band.reset(band_grid, metric.check_source, metric.source)) {
        LOGE(kTag, "empty grid for %s from %lu", spec.name, static_cast<unsigned long>(start));
        return Status::Unreadable;
    }
    // One read feeds both grids unless the range gives the band a read of its own.
    LongChartSeries::Feed feed{&line, spec.band_read ? nullptr : &band, metric.id, 0};
    LongChartSeries::Feed band_feed{nullptr, &band, metric.id, 0};
    LongHistory::ChartRead read = spec.read(history, caller, layout, &LongChartSeries::feedRecord, &feed);
    if (read == LongHistory::ChartRead::Read && spec.band_read) {
        read = spec.band_read(history, caller, layout, &LongChartSeries::feedRecord, &band_feed);
    }
    switch (read) {
        case LongHistory::ChartRead::Read:
            break;
        case LongHistory::ChartRead::Off:
            return Status::HistoryOff;
        case LongHistory::ChartRead::NoCard:
            return Status::NoCard;
        case LongHistory::ChartRead::Busy:
            return Status::Busy;
        case LongHistory::ChartRead::Failed:
            return Status::Unreadable;
    }
    if (feed.refused + band_feed.refused > 0) {
        LOGE(kTag, "%s chart left out %u invalid records", spec.name,
             static_cast<unsigned>(feed.refused + band_feed.refused));
    }
    line.samples(out.line);
    band.samples(out.band);
    band.spans(out.band_spans);
    out.line_grid = line_grid;
    out.band_grid = band_grid;
    return Status::Ready;
}

Status loadLines(Range range, const LongHistory &history, LongHistory::ChartCaller caller,
                 const LongChartSeries::Layout &layout, const Metric *metrics, size_t count, Lines &out) {
    const Spec &spec = specOf(range);
    out.lines.clear();
    if (!metrics || count == 0) {
        LOGE(kTag, "%s lines asked for no metric", spec.name);
        return Status::Unreadable;
    }
    const LongChartSeries::Grid grid{layout.start, layout.line_slot_seconds,
                                     LongChartSeries::slotsCovering(layout.start, layout.end,
                                                                    layout.line_slot_seconds)};
    std::vector<LongChartSeries::Builder> builders(count);
    std::vector<int> ids(count);
    for (size_t i = 0; i < count; ++i) {
        ids[i] = metrics[i].id;
        if (!builders[i].reset(grid, metrics[i].check_source, metrics[i].source)) {
            LOGE(kTag, "empty grid for %s lines from %lu", spec.name, static_cast<unsigned long>(layout.start));
            return Status::Unreadable;
        }
    }
    LongChartSeries::MultiFeed feed{builders.data(), ids.data(), count, 0};
    switch (spec.read(history, caller, layout, &LongChartSeries::feedRecords, &feed)) {
        case LongHistory::ChartRead::Read:
            break;
        case LongHistory::ChartRead::Off:
            return Status::HistoryOff;
        case LongHistory::ChartRead::NoCard:
            return Status::NoCard;
        case LongHistory::ChartRead::Busy:
            return Status::Busy;
        case LongHistory::ChartRead::Failed:
            return Status::Unreadable;
    }
    if (feed.refused > 0) {
        LOGE(kTag, "%s lines left out %u invalid records", spec.name, static_cast<unsigned>(feed.refused));
    }
    out.lines.resize(count);
    for (size_t i = 0; i < count; ++i) builders[i].samples(out.lines[i]);
    out.grid = grid;
    return Status::Ready;
}

} // namespace LongChartLoad
