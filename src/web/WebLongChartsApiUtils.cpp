// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "web/WebLongChartsApiUtils.h"

#include <errno.h>
#include <stdlib.h>

#include "ui/ChartPeriod.h"
#include "ui/UiStrings.h"

namespace WebLongChartsApiUtils {

namespace {

const char *deviceText(UiStrings::TextId id) { return UiStrings::englishText(id); }

void addValue(ArduinoJson::JsonArray array, bool valid, float value, float scale) {
    if (valid) {
        array.add(value * scale);
    } else {
        array.add(nullptr);
    }
}

void fillPeriods(ArduinoJson::JsonObject root, const Periods &periods) {
    root["oldest"] = periods.oldest;
    root["latest"] = periods.latest;
}

} // namespace

ParseResult parseRequest(const String &range, const String &metric, const String &period, bool outdoor,
                         bool derived) {
    ParseResult result;
    if (range == "month") {
        result.request.range = LongChartLoad::Range::Month;
    } else if (range == "year") {
        result.request.range = LongChartLoad::Range::Year;
    } else if (range == "lifetime") {
        result.request.range = LongChartLoad::Range::Lifetime;
    } else {
        result.error = "Unknown range (month, year or lifetime)";
        return result;
    }
    if (!(derived && WebDerivedCharts::specForKey(metric, result.request.derived)) &&
        !WebChartsUtils::chartMetricForKey(metric, outdoor, result.request.metric)) {
        result.error = "Unknown metric";
        return result;
    }
    if (period == "latest") {
        result.request.latest = true;
    } else {
        bool digits = period.length() > 0 && period.length() <= 9;
        for (size_t i = 0; digits && i < period.length(); ++i) digits = period[i] >= '0' && period[i] <= '9';
        if (!digits) {
            result.error = "Invalid period (a month index, a year or latest)";
            return result;
        }
        errno = 0;
        const long parsed = strtol(period.c_str(), nullptr, 10);
        if (errno == ERANGE) {
            result.error = "Invalid period (a month index, a year or latest)";
            return result;
        }
        result.request.period = static_cast<int32_t>(parsed);
    }
    result.ok = true;
    return result;
}

Failure loadFailure(LongChartLoad::Status status) {
    switch (status) {
        case LongChartLoad::Status::HistoryOff:
            return Failure{503, "off", deviceText(UiStrings::TextId::MsgChartHistoryOff)};
        case LongChartLoad::Status::NoCard:
            return Failure{503, "no_card", deviceText(UiStrings::TextId::MsgStorageNoCard)};
        case LongChartLoad::Status::Busy:
            return Failure{503, "busy", "Long-term history is busy; the chart loads on the next refresh"};
        case LongChartLoad::Status::Unreadable:
            return Failure{500, "unreadable", deviceText(UiStrings::TextId::MsgChartHistoryUnreadable)};
        case LongChartLoad::Status::Ready:
            break;
    }
    return Failure{500, "unreadable", "Chart load reported ready without a chart"};
}

Failure clockNotSet() { return Failure{503, "clock_not_set", deviceText(UiStrings::TextId::MsgChartClockNotSet)}; }

Failure rangeOff(LongChartLoad::Range range) {
    switch (range) {
        case LongChartLoad::Range::Year:
            return Failure{404, "year_off", "The Year chart is off (Device Charts settings)"};
        case LongChartLoad::Range::Lifetime:
            return Failure{404, "lifetime_off", "The Lifetime chart is off (Device Charts settings)"};
        case LongChartLoad::Range::Month:
            break;
    }
    return Failure{404, "month_off", "The Month chart is off (Device Charts settings)"};
}

Failure noSuchPeriod(LongChartLoad::Range range) {
    switch (range) {
        case LongChartLoad::Range::Year:
            return Failure{400, "no_period", "No such year in the long-term history"};
        case LongChartLoad::Range::Lifetime:
            return Failure{400, "no_period", "The Lifetime chart has one period: 0 or latest"};
        case LongChartLoad::Range::Month:
            break;
    }
    return Failure{400, "no_period", "No such month in the long-term history"};
}

void fillFailureJson(ArduinoJson::JsonObject root, const Failure &failure, const Periods *periods) {
    root["success"] = false;
    root["status"] = failure.status;
    root["error"] = failure.message;
    if (periods) fillPeriods(root, *periods);
}

void fillChartJson(ArduinoJson::JsonObject root, LongChartLoad::Range range,
                   const char *metric_key, const char *unit, float scale, int32_t period,
                   const Periods &periods, const LongChartLoad::Chart &chart) {
    root["success"] = true;
    root["status"] = "ok";
    root["range"] = LongChartLoad::name(range);
    root["metric"] = metric_key;
    root["unit"] = unit;
    root["period"] = period;
    switch (range) {
        case LongChartLoad::Range::Month:
            root["year"] = ChartPeriod::monthYear(period);
            root["month"] = ChartPeriod::monthOfYear(period);
            break;
        case LongChartLoad::Range::Year:
            root["year"] = period;
            break;
        case LongChartLoad::Range::Lifetime:
            break; // one period, from the oldest record to now
    }
    fillPeriods(root, periods);

    ArduinoJson::JsonObject line = root["line"].to<ArduinoJson::JsonObject>();
    line["start"] = chart.line_grid.first_start;
    line["slot_seconds"] = chart.line_grid.slot_seconds;
    ArduinoJson::JsonArray mean = line["mean"].to<ArduinoJson::JsonArray>();
    ArduinoJson::JsonArray line_min = line["min"].to<ArduinoJson::JsonArray>();
    ArduinoJson::JsonArray line_max = line["max"].to<ArduinoJson::JsonArray>();
    for (const ChartPlot::Sample &s : chart.line) {
        addValue(mean, s.valid, s.mean, scale);
        addValue(line_min, s.valid && s.has_range, s.low, scale);
        addValue(line_max, s.valid && s.has_range, s.high, scale);
    }

    ArduinoJson::JsonObject band = root["band"].to<ArduinoJson::JsonObject>();
    band["start"] = chart.band_grid.first_start;
    band["slot_seconds"] = chart.band_grid.slot_seconds;
    ArduinoJson::JsonArray band_min = band["min"].to<ArduinoJson::JsonArray>();
    ArduinoJson::JsonArray band_max = band["max"].to<ArduinoJson::JsonArray>();
    ArduinoJson::JsonArray span_start = band["span_start"].to<ArduinoJson::JsonArray>();
    ArduinoJson::JsonArray span_end = band["span_end"].to<ArduinoJson::JsonArray>();
    for (size_t i = 0; i < chart.band.size(); ++i) {
        const ChartPlot::Sample &s = chart.band[i];
        const bool drawn = s.valid && s.has_range && i < chart.band_spans.size() && chart.band_spans[i].valid;
        addValue(band_min, drawn, s.low, scale);
        addValue(band_max, drawn, s.high, scale);
        if (drawn) {
            span_start.add(chart.band_spans[i].start);
            span_end.add(chart.band_spans[i].end);
        } else {
            span_start.add(nullptr);
            span_end.add(nullptr);
        }
    }
}

} // namespace WebLongChartsApiUtils
