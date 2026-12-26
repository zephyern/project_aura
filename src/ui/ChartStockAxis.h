// SPDX-FileCopyrightText: 2025-2026 Volodymyr Papush (21CNCStudio)
// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdint.h>

// The single-sensor charts' stock value range: the range, step and grid lines
// the charts have always used, unchanged (docs/CHARTS_HISTORY.md, "Value
// axis"). The charts use it while charts.axis_enabled is off; with it on they
// use ChartValueAxis instead. The formulas are the ones that were written
// inline in UiControllerGraphs*.cpp, moved here unchanged so they can be
// tested on the host.
namespace ChartStockAxis {

struct Range {
    float y_min_display = 0.0f;  // bottom of the axis, display units
    float y_max_display = 0.0f;  // top of the axis, display units
    float step = 1.0f;           // the grid line step, display units
    int32_t y_min = 0;           // bottom in chart coordinates (value * point_scale)
    int32_t y_max = 1;           // top in chart coordinates
    uint8_t horizontal_divisions = 3;
};

// The gas, particle and CO charts' shared formula.
struct Config {
    float fallback_center = 0.0f;
    float min_span = 1.0f;
    float fallback_half_span = 0.0f;
    float fallback_step = 1.0f;
    float last_resort_step = 1.0f;
    float point_scale = 1.0f;
    int32_t min_coord_span = 10;
    bool clamp_min_zero = false;
    bool ensure_display_span_after_clamp = false;
};
Range standard(float scale_min, float scale_max, float latest_value, const Config &config);

// The temperature chart (chart coordinates are tenths of a degree).
struct TemperatureConfig {
    float min_span = 1.0f;
    float fallback = 0.0f;  // centre when there is no reading
    bool units_c = true;
    uint8_t horizontal_divisions_min = 3;
    uint8_t horizontal_divisions_max = 12;
};
Range temperature(float scale_min, float scale_max, float latest_value, const TemperatureConfig &config);

// The relative humidity chart: 0-100 %, chart coordinates in tenths.
Range humidity(float scale_min, float scale_max);

// The pressure chart, in hPa or inHg.
Range pressure(float scale_min, float scale_max, float latest_value, float fallback, bool inhg, float point_scale);

} // namespace ChartStockAxis
