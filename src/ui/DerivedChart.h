// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdint.h>

#include "core/DerivedMetrics.h"
#include "modules/ChartsHistory.h"
#include "modules/DisplayThresholds.h"
#include "ui/ChartPlot.h"

// The device charts of the four derived readings (dew point, absolute
// humidity, mold risk, AQI), behind charts.derived_enabled
// (docs/CHARTS_HISTORY.md, "Derived readings"). The parts that need no LVGL,
// so they are tested on the host; UiControllerGraphsDerived.cpp draws.
namespace DerivedChart {

// Whether a derived reading's info page has a chart. With the switch off it
// never does: the page is the author's text page, unchanged.
bool hasChart(bool switch_on);

// One point of a 1h/3h/24h chart, worked out from one five-minute entry of
// ChartsHistory with the same formula the device shows now. Missing or
// refused inputs give an invalid sample (a gap), never zero. A derived point
// has no min/max range: it comes from the entry's means.
ChartPlot::Sample sample(const ChartsHistory::Entry &entry, DerivedMetrics::Id id);

// The chart's coloured zones, from the author's thresholds.
enum class Tone : uint8_t { Green, Yellow, Orange, Red };
constexpr uint8_t kMaxZones = 7;
struct Zones {
    uint8_t count = 0;              // number of zones; bounds has count + 1 entries
    float bounds[kMaxZones + 1]{};  // ascending, display units
    Tone tones[kMaxZones]{};
};
// Dew point and absolute humidity: the seven bands of their DisplayThresholds
// range (dew point in degrees F when units_c is false). Mold risk: 0-2 green,
// 3-4 yellow, 5-7 orange, 8-10 red, as the page's dot. AQI: the
// AirQualityEngine bands as the page's dot colours them (up to 50 green, up
// to 75 yellow, above red). False for an unknown id.
bool zones(DerivedMetrics::Id id, const DisplayThresholds::Config &thresholds, bool units_c, Zones &out);

}  // namespace DerivedChart
