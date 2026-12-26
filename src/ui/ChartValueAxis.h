// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stddef.h>
#include <stdint.h>

#include "ui/MultiChartAxis.h"

// The value labels up the left side of a single-sensor chart
// (docs/CHARTS_HISTORY.md, "Value axis"). The range is fitted by the
// multi-sensor chart's MultiChartAxis::fit, so both charts pick their round
// steps the same way; each label is a step value with the sensor's unit.
namespace ChartValueAxis {

// Labels from the bottom grid line to the top one (our pick: 5).
constexpr uint8_t kLabels = MultiChartAxis::kDivisions + 1;
// Room the plot gives up on the left for the labels (our pick: 40 px). A
// wider label (e.g. "1200ppm") widens it so no label is cut.
constexpr int32_t kMinMarginPx = 40;
// Space between a label's right end and the plot.
constexpr int32_t kLabelGapPx = 4;

// The axis fits the readings themselves. Readings within this many stored
// steps (1 / point_scale) of each other, a flat line included, get an axis
// of exactly that many stored steps, one per grid division (our pick: 4,
// e.g. 0-4 #/cm3 for a flat PM0.5 reading of 2, 20.8-21.2 C for a flat
// 21.0 C, 418-422 ppm for a flat 420 ppm CO2).
constexpr long kFlatSpanSteps = MultiChartAxis::kDivisions;

struct Limits {
    // Chart value per display unit (the series stores value * point_scale).
    float point_scale = 1.0f;
    // Values that cannot be negative (concentrations): the axis never goes
    // below zero.
    bool floor_zero = false;
    // Values with an upper limit (relative humidity 100 %); has_ceiling off
    // means none.
    bool has_ceiling = false;
    float ceiling = 0.0f;
};

struct Range {
    MultiChartAxis::Axis axis; // display units: min, step, decimals
    int32_t coord_min = 0;     // chart values of the bottom and top grid lines
    int32_t coord_max = 1;
};

// The round axis for values in [low, high], fitted to the values alone:
// the MAX/MIN/NOW tags never widen it (they go where they fit,
// ChartTags::place). False when low or high is not finite, low > high, or
// the limits are not usable.
bool fit(float low, float high, const Limits &limits, Range &out);

// The value of label i (0 = bottom grid line).
float labelValue(const MultiChartAxis::Axis &axis, uint8_t index);

// "<value><unit>", the value with the axis' decimals. False when it does not
// fit in len.
bool formatLabel(float value, uint8_t decimals, const char *unit, char *buf, size_t len);

// Left margin for labels whose widest one is widest_px wide.
int32_t marginFor(int32_t widest_px);

} // namespace ChartValueAxis
