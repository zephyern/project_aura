// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stddef.h>
#include <stdint.h>

// The line colours of the multi-sensor chart, one per ChartsHistory::Metric in
// that order (docs/CHARTS_HISTORY.md, "Multi-sensor chart"). The web
// dashboard's multi-sensor chart uses the same colours (MULTI_LINE_COLORS in
// WebTemplatesDashboardAp.cpp).
//
// Any two of these lines can be on the chart together, so every pair must be
// told apart at a glance on the dark chart: test_multi_chart_palette fails if
// two colours are less than kMinDistance apart (CIEDE2000) or one is darker
// than kMinLightness (CIELAB L*). For scale: the old CO2 blue (#4FC3F7) and
// the outdoor cyan were 12.8 apart and looked the same as 3 px lines.
//
// Outdoor keeps the cyan of the temperature chart's outdoor line, so it is the
// same line on both charts; the others were moved as little as the distance
// allowed.
namespace MultiChartPalette {

constexpr float kMinDistance = 20.0f;
constexpr float kMinLightness = 55.0f;

constexpr uint32_t kOutdoorTemperature = 0x00E5FF;

constexpr uint32_t kColours[] = {
    0x00AAFF,            // CO2
    0xFF8A65,            // temperature
    0x88EECC,            // humidity
    0xCC66DD,            // pressure
    0xFFBBCC,            // CO
    0xCCFF77,            // VOC
    0xFFCC44,            // NOx
    0xFF5588,            // HCHO
    0x669999,            // PM0.5
    0x7986CB,            // PM1
    0xAA8833,            // PM2.5
    0xA1887F,            // PM4
    0x55BB55,            // PM10
    0xDDEEFF,            // optional gas
    kOutdoorTemperature, // outdoor temperature
};
constexpr size_t kCount = sizeof(kColours) / sizeof(kColours[0]);

} // namespace MultiChartPalette
