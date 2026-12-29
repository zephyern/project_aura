// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <stdint.h>
#include <time.h>

#include "ui/LongChartLoad.h"
#include "web/WebChartsUtils.h"
#include "web/WebDerivedCharts.h"

// GET /api/charts/long (docs/CHARTS_HISTORY.md): the web dashboard's Month,
// Year and Lifetime charts, read from the long-term history by the device's own reader
// (LongChartLoad), with the device's own messages when they cannot be read.
namespace WebLongChartsApiUtils {

// range=month|year|lifetime&metric=<chart key>&period=<0, -1, -2, ...>|latest
// Month and Year: 0 is the rolling window ending today, -1 the one before it
// (ChartPeriod); Lifetime: 0 only. latest is 0.
struct Request {
    LongChartLoad::Range range = LongChartLoad::Range::Month;
    // Exactly one is set: a stored metric, or a derived reading (while
    // charts.derived_enabled is on; web/WebDerivedCharts.h).
    const WebChartsUtils::ChartMetricSpec *metric = nullptr;
    const WebDerivedCharts::Spec *derived = nullptr;
    bool latest = false;
    int32_t period = 0;
};
struct ParseResult {
    bool ok = false;
    const char *error = "";
    Request request;
};
// `outdoor`: weather is on, so "outdoor_temp" is a metric (docs/WEATHER.md).
// `derived`: charts.derived_enabled is on, so dew_point, abs_humidity,
// mold_risk and aqi are metrics; off, they are unknown keys, as before.
ParseResult parseRequest(const String &range, const String &metric, const String &period, bool outdoor,
                         bool derived);

// The periods that can be shown (LongChartLoad::navigator).
struct Periods {
    int32_t oldest = 0;
    int32_t latest = 0;
};

// An answer without a chart.
struct Failure {
    int http_status = 500;
    // For the page: off, no_card, busy, unreadable, clock_not_set, no_period.
    const char *status = "";
    const char *message = ""; // shown on the page as it is
};
// For a load that was not Ready.
Failure loadFailure(LongChartLoad::Status status);
Failure clockNotSet();
Failure noSuchPeriod(LongChartLoad::Range range);
// `periods` is left out when null (the clock is not set).
void fillFailureJson(ArduinoJson::JsonObject root, const Failure &failure, const Periods *periods);

// The chart: the line (mean, min, max per slot: three hours for Month, a
// day for Year, a ladder level for Lifetime) and the band (min, max and the
// covered time per band slot), null
// where a slot has no record. Values in the units of /api/charts (`scale`
// turns stored ppm into ppb for a SEN0321 optional gas sensor).
// `metric_key` is the chart key the request named. A derived reading's
// answer then gets its zones from WebDerivedCharts::fillZonesJson. `window`
// is the Month or Year window on show, sent as its first and last day (day
// keys YYYYMMDD, the device's local days, for the page's title); null for
// Lifetime.
void fillChartJson(ArduinoJson::JsonObject root, LongChartLoad::Range range,
                   const char *metric_key, const char *unit, float scale, int32_t period,
                   const ChartPeriod::Window *window, const Periods &periods, const LongChartLoad::Chart &chart);

} // namespace WebLongChartsApiUtils
