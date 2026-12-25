// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/LongChartLoad.h"

#include "core/Logger.h"

namespace LongChartLoad {

namespace {

constexpr const char *kTag = "Charts";

} // namespace

bool monthSpan(int32_t month_index, uint32_t &start, uint32_t &end) {
    return ChartPeriod::localMonthBounds(month_index, start, end);
}

bool monthNavigator(const LongHistory &history, time_t now, ChartPeriod::Navigator &out) {
    int32_t now_month = 0;
    if (!ChartPeriod::localMonthIndexAt(now, now_month)) return false;
    uint32_t first_day = 0;
    const int32_t oldest = history.firstDayKey(first_day) ? ChartPeriod::monthIndexOfDayKey(first_day) : now_month;
    out = ChartPeriod::make(oldest, now_month, now_month);
    return true;
}

Status loadMonth(const LongHistory &history, LongHistory::ChartCaller caller, int32_t month_index,
                 const Metric &metric, Chart &out) {
    uint32_t start = 0;
    uint32_t end = 0;
    if (!monthSpan(month_index, start, end)) {
        LOGE(kTag, "no local bounds for month %ld", static_cast<long>(month_index));
        return Status::Unreadable;
    }
    constexpr uint32_t kLineSlot = LongChartSeries::kMonthLineSlotSeconds;
    constexpr uint32_t kBandSlot = LongChartSeries::kMonthBandSlotSeconds;
    const LongChartSeries::Grid line_grid{start, kLineSlot, LongChartSeries::slotsCovering(start, end, kLineSlot)};
    const LongChartSeries::Grid band_grid{start, kBandSlot, LongChartSeries::slotsCovering(start, end, kBandSlot)};
    LongChartSeries::Builder line;
    LongChartSeries::Builder band;
    if (!line.reset(line_grid, metric.check_source, metric.source) ||
        !band.reset(band_grid, metric.check_source, metric.source)) {
        LOGE(kTag, "empty grid for month %ld", static_cast<long>(month_index));
        return Status::Unreadable;
    }
    // The line from the hourly records, the band from the daily records.
    LongChartSeries::Feed line_feed{&line, nullptr, metric.id, 0};
    LongChartSeries::Feed band_feed{nullptr, &band, metric.id, 0};
    LongHistory::ChartRead read = history.hourlyChart(caller, start, end, &LongChartSeries::feedRecord, &line_feed);
    if (read == LongHistory::ChartRead::Read) {
        read = history.dailyChart(caller, start, end, &LongChartSeries::feedRecord, &band_feed);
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
    if (line_feed.refused + band_feed.refused > 0) {
        LOGE(kTag, "month chart left out %u invalid records",
             static_cast<unsigned>(line_feed.refused + band_feed.refused));
    }
    line.samples(out.line);
    band.samples(out.band);
    band.spans(out.band_spans);
    out.line_grid = line_grid;
    out.band_grid = band_grid;
    return Status::Ready;
}

} // namespace LongChartLoad
