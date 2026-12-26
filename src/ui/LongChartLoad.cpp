// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/LongChartLoad.h"

#include "core/Logger.h"
#include "modules/HourlySummary.h"

namespace LongChartLoad {

namespace {

constexpr const char *kTag = "Charts";
// Year view: one point per day for both. A local day is 23-25 hours, but a
// daily record goes to the slot holding its middle, which a daylight saving
// shift of one hour cannot move out of its 24-hour slot.
constexpr uint32_t kYearSlotSeconds = 24U * HourlySummary::kHourSeconds;

int32_t yearOfDayKey(uint32_t day_key) { return ChartPeriod::yearOfDayKey(day_key); }
int32_t monthOfDayKey(uint32_t day_key) { return ChartPeriod::monthIndexOfDayKey(day_key); }

using ReadFn = LongHistory::ChartRead (LongHistory::*)(LongHistory::ChartCaller caller, uint32_t start,
                                                       uint32_t end, LongHistory::ChartRecordFn fn,
                                                       void *context) const;

struct Spec {
    const char *name;
    uint32_t line_slot_seconds;
    uint32_t band_slot_seconds;
    // The read for the line, and for the band too unless band_read is set.
    ReadFn read;
    // The band's own read (Month: the daily records), or nullptr.
    ReadFn band_read;
    bool (*bounds)(int32_t period, uint32_t &start, uint32_t &end);
    bool (*period_at)(time_t epoch, int32_t &period);
    int32_t (*period_of_day)(uint32_t day_key);
};

// Indexed by Range.
const Spec kSpecs[kRangeCount] = {
    {"month", LongChartSeries::kMonthLineSlotSeconds, LongChartSeries::kMonthBandSlotSeconds,
     &LongHistory::hourlyChart, &LongHistory::dailyChart, &ChartPeriod::localMonthBounds,
     &ChartPeriod::localMonthIndexAt, &monthOfDayKey},
    {"year", kYearSlotSeconds, kYearSlotSeconds, &LongHistory::dailyChart, nullptr, &ChartPeriod::localYearBounds,
     &ChartPeriod::localYearAt, &yearOfDayKey},
};

const Spec &specOf(Range range) { return kSpecs[static_cast<size_t>(range)]; }

} // namespace

const char *name(Range range) { return specOf(range).name; }

uint32_t lineSlotSeconds(Range range) { return specOf(range).line_slot_seconds; }

bool span(Range range, int32_t period, uint32_t &start, uint32_t &end) {
    return specOf(range).bounds(period, start, end);
}

bool navigator(Range range, const LongHistory &history, time_t now, ChartPeriod::Navigator &out) {
    const Spec &spec = specOf(range);
    int32_t now_period = 0;
    if (!spec.period_at(now, now_period)) return false;
    uint32_t first_day = 0;
    const int32_t oldest = history.firstDayKey(first_day) ? spec.period_of_day(first_day) : now_period;
    out = ChartPeriod::make(oldest, now_period, now_period);
    return true;
}

Status load(Range range, const LongHistory &history, LongHistory::ChartCaller caller, int32_t period,
            const Metric &metric, Chart &out) {
    const Spec &spec = specOf(range);
    uint32_t start = 0;
    uint32_t end = 0;
    if (!spec.bounds(period, start, end)) {
        LOGE(kTag, "no local bounds for %s %ld", spec.name, static_cast<long>(period));
        return Status::Unreadable;
    }
    const LongChartSeries::Grid line_grid{start, spec.line_slot_seconds,
                                          LongChartSeries::slotsCovering(start, end, spec.line_slot_seconds)};
    const LongChartSeries::Grid band_grid{start, spec.band_slot_seconds,
                                          LongChartSeries::slotsCovering(start, end, spec.band_slot_seconds)};
    LongChartSeries::Builder line;
    LongChartSeries::Builder band;
    if (!line.reset(line_grid, metric.check_source, metric.source) ||
        !band.reset(band_grid, metric.check_source, metric.source)) {
        LOGE(kTag, "empty grid for %s %ld", spec.name, static_cast<long>(period));
        return Status::Unreadable;
    }
    // One read feeds both grids unless the range gives the band a read of its own.
    LongChartSeries::Feed feed{&line, spec.band_read ? nullptr : &band, metric.id, 0};
    LongChartSeries::Feed band_feed{nullptr, &band, metric.id, 0};
    LongHistory::ChartRead read = (history.*spec.read)(caller, start, end, &LongChartSeries::feedRecord, &feed);
    if (read == LongHistory::ChartRead::Read && spec.band_read) {
        read = (history.*spec.band_read)(caller, start, end, &LongChartSeries::feedRecord, &band_feed);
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
