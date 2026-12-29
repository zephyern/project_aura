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
// than kMinLightness (CIELAB L*). Lines that are often shown together (same
// unit, or temperature, outdoor and CO2) must be kMinDistanceTogether apart. For scale: the old CO2 blue (#4FC3F7) and
// the outdoor cyan were 12.8 apart and looked the same as 3 px lines.
//
// Outdoor keeps the cyan of the temperature chart's outdoor line, so it is the
// same line on both charts; CO2, the line most often beside it, is no longer
// blue. The others
// were picked by a search that kept each as close to its old colour as the
// distances allowed.
namespace MultiChartPalette {

constexpr float kMinDistance = 20.0f;
constexpr float kMinDistanceTogether = 32.0f;
constexpr float kMinLightness = 55.0f;

constexpr uint32_t kOutdoorTemperature = 0x00E5FF;

constexpr uint32_t kColours[] = {
    0x9999FF,            // CO2
    0xFF6644,            // temperature
    0x44AA99,            // humidity
    0xFFAAFF,            // pressure
    0x999944,            // CO
    0xBBFFBB,            // VOC
    0xFFBB11,            // NOx
    0xF06292,            // HCHO
    0xDDEEFF,            // PM0.5
    0xDD44FF,            // PM1
    0x33AAEE,            // PM2.5
    0xA1887F,            // PM4
    0x33BB44,            // PM10
    0xFFCCBB,            // optional gas
    kOutdoorTemperature, // outdoor temperature
};
constexpr size_t kCount = sizeof(kColours) / sizeof(kColours[0]);

} // namespace MultiChartPalette
