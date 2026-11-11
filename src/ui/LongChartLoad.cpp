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

int32_t yearOfDayKey(uint32_t day_key) { return ChartPeriod::yearOfDayKey(day_key); }
int32_t monthOfDayKey(uint32_t day_key) { return ChartPeriod::monthIndexOfDayKey(day_key); }
// Lifetime has a single period, 0, once the clock is trusted.
bool lifetimeAt(time_t epoch, int32_t &period) {
    int32_t year = 0;
    if (!ChartPeriod::localYearAt(epoch, year)) return false;
    period = 0;
    return true;
}
int32_t lifetimeOfDayKey(uint32_t) { return 0; }

bool monthLayout(int32_t month_index, uint32_t, time_t, LongChartSeries::Layout &out) {
    out.line_slot_seconds = LongChartSeries::kMonthLineSlotSeconds;
    out.band_slot_seconds = LongChartSeries::kMonthBandSlotSeconds;
    return ChartPeriod::localMonthBounds(month_index, out.start, out.end);
}

bool yearLayout(int32_t year, uint32_t, time_t, LongChartSeries::Layout &out) {
    out.line_slot_seconds = kYearSlotSeconds;
    out.band_slot_seconds = kYearSlotSeconds;
    return ChartPeriod::localYearBounds(year, out.start, out.end);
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
    bool (*period_at)(time_t epoch, int32_t &period);
    int32_t (*period_of_day)(uint32_t day_key);
    bool has_periods;
};

// Indexed by Range.
const Spec kSpecs[kRangeCount] = {
    {"month", &monthLayout, &readHourly, &readDaily, &ChartPeriod::localMonthIndexAt, &monthOfDayKey, true},
    {"year", &yearLayout, &readDaily, nullptr, &ChartPeriod::localYearAt, &yearOfDayKey, true},
    {"lifetime", &lifetimeLayout, &readWeekly, nullptr, &lifetimeAt, &lifetimeOfDayKey, false},
};

const Spec &specOf(Range range) { return kSpecs[static_cast<size_t>(range)]; }

} // namespace

const char *name(Range range) { return specOf(range).name; }

bool hasPeriods(Range range) { return specOf(range).has_periods; }

bool navigator(Range range, const LongHistory &history, time_t now, ChartPeriod::Navigator &nav, uint32_t &first) {
    const Spec &spec = specOf(range);
    int32_t now_period = 0;
    if (!spec.period_at(now, now_period)) return false;
    first = 0;
    if (!spec.has_periods) {
        // No periods: the chart runs from the oldest record (or from now
        // when nothing is recorded yet) to the present.
        uint32_t start = 0;
        first = history.firstRecordStart(start) ? start : static_cast<uint32_t>(now);
        nav = ChartPeriod::make(now_period, now_period, now_period);
        return true;
    }
    uint32_t first_day = 0;
    const int32_t oldest = history.firstDayKey(first_day) ? spec.period_of_day(first_day) : now_period;
    nav = ChartPeriod::make(oldest, now_period, now_period);
    return true;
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

} // namespace LongChartLoad
