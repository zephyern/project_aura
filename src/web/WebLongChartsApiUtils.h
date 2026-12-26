// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <stdint.h>
#include <time.h>

#include "ui/LongChartLoad.h"
#include "web/WebChartsUtils.h"

// GET /api/charts/long (docs/CHARTS_HISTORY.md): the web dashboard's Month
// chart, read from the long-term history by the device's own reader
// (LongChartLoad), with the device's own messages when it cannot be read.
namespace WebLongChartsApiUtils {

// range=month&metric=<chart key>&period=<month index>|latest
struct Request {
    const WebChartsUtils::ChartMetricSpec *metric = nullptr;
    bool latest = false;
    int32_t period = 0;
};
struct ParseResult {
    bool ok = false;
    const char *error = "";
    Request request;
};
ParseResult parseRequest(const String &range, const String &metric, const String &period);

// The months that can be shown (LongChartLoad::monthNavigator).
struct Periods {
    int32_t oldest = 0;
    int32_t latest = 0;
};

// An answer without a chart.
struct Failure {
    int http_status = 500;
    const char *status = "";  // for the page: off, no_card, busy, unreadable, clock_not_set, month_off, no_period
    const char *message = ""; // shown on the page as it is
};
// For a load that was not Ready.
Failure loadFailure(LongChartLoad::Status status);
Failure clockNotSet();
Failure monthOff();
Failure noSuchPeriod();
// `periods` is left out when null (the clock is not set).
void fillFailureJson(ArduinoJson::JsonObject root, const Failure &failure, const Periods *periods);

// The chart: the line (mean, min, max per three-hour slot) and the band (min,
// max and the covered time per local day), null where a slot has no record.
// Values in the units of /api/charts (`scale` turns stored ppm into ppb for
// a SEN0321 optional gas sensor).
void fillMonthJson(ArduinoJson::JsonObject root, const WebChartsUtils::ChartMetricSpec &metric, const char *unit,
                   float scale, int32_t period, const Periods &periods, const LongChartLoad::Chart &chart);

} // namespace WebLongChartsApiUtils
