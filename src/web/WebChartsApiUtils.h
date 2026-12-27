// SPDX-FileCopyrightText: 2025-2026 Volodymyr Papush (21CNCStudio)
// SPDX-License-Identifier: GPL-3.0-or-later
// GPL-3.0-or-later: https://www.gnu.org/licenses/gpl-3.0.html
// Want to use this code in a commercial product while keeping modifications proprietary?
// Purchase a Commercial License: see COMMERCIAL_LICENSE_SUMMARY.md

#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

#include "modules/ChartsHistory.h"
#include "modules/DisplayThresholds.h"

namespace WebChartsApiUtils {

// The /api/charts JSON shape version. Independent of the flash block schema
// (ChartsHistory::kSchemaVersion): v4 added outdoor temperature, which the
// chart API carries only as one more series while weather is on, so the shape
// is unchanged.
constexpr uint16_t kWebChartSchemaVersion = 3;

class HistoryView {
public:
    virtual ~HistoryView() = default;

    virtual bool entryFromOldest(uint16_t, ChartsHistory::Entry &) const { return false; }
    virtual uint16_t count() const = 0;
    virtual uint32_t latestEpoch() const = 0;
    virtual bool latestMetric(ChartsHistory::Metric metric, float &out_value) const = 0;
    virtual bool metricValueFromOldest(uint16_t offset,
                                       ChartsHistory::Metric metric,
                                       float &value,
                                       bool &valid) const = 0;
};

// Bounded, durable records from exactly the same history as local charts.
void fillHistoryJson(ArduinoJson::JsonObject root, const HistoryView &history,
                     uint32_t after_epoch = 0, uint16_t limit = 8);

void fillJson(ArduinoJson::JsonObject root,
              const HistoryView &history,
              const String &window_arg,
              const String &group_arg,
              const char *optional_gas_unit = "ppm",
              bool include_statistics = false,
              bool include_outdoor = false);

// /api/charts?group=derived while charts.derived_enabled is on: the frame of
// fillJson (same fields, record_kind and timestamps) with the four derived
// readings as its series, each point worked out from one entry when asked
// for (web/WebDerivedCharts.h), and their zones from `thresholds`. With the
// switch off the handler never calls this, so "derived" is an unknown group
// for fillJson, as before.
void fillDerivedJson(ArduinoJson::JsonObject root, const HistoryView &history, const String &window_arg,
                     const DisplayThresholds::Config &thresholds);

} // namespace WebChartsApiUtils
