// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <stddef.h>
#include <stdint.h>

#include "core/DerivedMetrics.h"
#include "modules/DisplayThresholds.h"
#include "web/WebChartsApiUtils.h"

// The web dashboard's charts of the four derived readings (dew point,
// absolute humidity, mold risk, AQI), behind charts.derived_enabled, the
// counterpart of the device's charts on their sensor pages
// (docs/CHARTS_HISTORY.md, "Derived readings"). With the switch off none of
// this is reached and every answer is the author's.
//
// 1h/3h/24h: each point is worked out when the chart is asked for, from one
// five-minute ChartsHistory entry, with the device's own calculation
// (DerivedMetrics::fromEntry); nothing is stored. Month/Year/Lifetime: the
// derived columns of the SD history log, read by the device's own reader.
namespace WebDerivedCharts {

// One derived reading as the web charts it: its key is DerivedMetrics::key().
struct Spec {
    DerivedMetrics::Id id;
    const char *unit; // as stored: dew point in C (the page converts to F)
};

// The four, in the page's card order: dew point, absolute humidity, mold
// risk, AQI. False at or past kCount.
bool specAt(size_t index, const Spec *&out);
// The spec of a key (dew_point, abs_humidity, mold_risk, aqi); false for any
// other key.
bool specForKey(const String &key, const Spec *&out);

// Adds "zones" to `parent`: the chart's coloured zones exactly as the device
// draws them (DerivedChart::zones, in C for the dew point):
//   {"bounds": [null, b1, ..., null], "tones": ["green", ...]}
// with one more bound than tones; the open outer ends are null. False (and
// nothing added) for an unknown id.
bool fillZonesJson(ArduinoJson::JsonObject parent, DerivedMetrics::Id id,
                   const DisplayThresholds::Config &thresholds);

// The four series of /api/charts?group=derived over a window of
// `window_points` slots, of which the first `missing_prefix` are before the
// history starts and the rest are entries from `start_offset` on. Each series
// has key, unit, latest (the newest entry that gives a value, else null),
// values (null where an input is missing or the formula refuses it: a gap,
// never zero) and zones. No min, max or other statistics even with stats=1:
// a derived point comes from the entry's means and has no range, so the band
// has nothing to draw, as on the device (DerivedChart::sample).
void fillSeriesJson(ArduinoJson::JsonArray series, const WebChartsApiUtils::HistoryView &history,
                    uint16_t window_points, uint16_t missing_prefix, uint16_t start_offset,
                    const DisplayThresholds::Config &thresholds);

}  // namespace WebDerivedCharts
