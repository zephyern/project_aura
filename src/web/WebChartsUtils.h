// SPDX-FileCopyrightText: 2025-2026 Volodymyr Papush (21CNCStudio)
// SPDX-License-Identifier: GPL-3.0-or-later
// GPL-3.0-or-later: https://www.gnu.org/licenses/gpl-3.0.html
// Want to use this code in a commercial product while keeping modifications proprietary?
// Purchase a Commercial License: see COMMERCIAL_LICENSE_SUMMARY.md

#pragma once

#include <Arduino.h>
#include <stddef.h>
#include <stdint.h>

#include "modules/ChartsHistory.h"

namespace WebChartsUtils {

struct ChartMetricSpec {
    const char *key;
    const char *unit;
    ChartsHistory::Metric metric;
};

uint16_t chartWindowPoints(const String &window_arg, const char *&window_name);
// Every chart metric, in group order (core, gases, pm).
size_t chartMetricCount();
// False at or past chartMetricCount().
bool chartMetricAt(size_t index, const ChartMetricSpec *&spec);
void chartGroupMetrics(const String &group_arg,
                       const char *&group_name,
                       const ChartMetricSpec *&metrics,
                       size_t &metric_count);
// The group of the four derived readings ("derived", any case or spacing),
// which /api/charts answers only while charts.derived_enabled is on
// (web/WebDerivedCharts.h); chartGroupMetrics() does not know it.
bool chartGroupIsDerived(const String &group_arg);
// The outdoor temperature line (docs/WEATHER.md): in no group; /api/charts
// adds it to the core group, after temperature, while weather is on.
extern const ChartMetricSpec kChartOutdoorMetric;
// The metric of a chart key ("co2", "temperature", ...) in any group, and
// "outdoor_temp" when `outdoor` is true; false for an unknown key.
bool chartMetricForKey(const String &key, bool outdoor, const ChartMetricSpec *&spec);

} // namespace WebChartsUtils
