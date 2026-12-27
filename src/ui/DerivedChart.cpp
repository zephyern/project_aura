// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/DerivedChart.h"

namespace DerivedChart {

namespace {

// Far beyond any reading: the open ends of the outer zones.
constexpr float kLowerOpen = -1000.0f;
constexpr float kUpperOpen = 1000.0f;

float toFahrenheit(float c) { return (c * 9.0f / 5.0f) + 32.0f; }

// The seven bands of a DisplayThresholds range, as the RH chart draws them.
void rangeZones(const DisplayThresholds::Range &r, bool fahrenheit, Zones &out) {
    const float bounds[kMaxZones + 1] = {kLowerOpen,  r.orange_min, r.yellow_min, r.good_min,
                                         r.good_max,  r.yellow_max, r.orange_max, kUpperOpen};
    static const Tone tones[kMaxZones] = {Tone::Red,    Tone::Orange, Tone::Yellow, Tone::Green,
                                          Tone::Yellow, Tone::Orange, Tone::Red};
    out.count = kMaxZones;
    for (uint8_t i = 0; i <= kMaxZones; ++i) {
        const bool open_end = (i == 0) || (i == kMaxZones);
        out.bounds[i] = (fahrenheit && !open_end) ? toFahrenheit(bounds[i]) : bounds[i];
    }
    for (uint8_t i = 0; i < kMaxZones; ++i) {
        out.tones[i] = tones[i];
    }
}

}  // namespace

bool hasChart(bool switch_on) { return switch_on; }

ChartPlot::Sample sample(const ChartsHistory::Entry &entry, DerivedMetrics::Id id) {
    ChartPlot::Sample out{};
    const DerivedMetrics::Value value = DerivedMetrics::fromEntry(entry, id);
    if (!value.ok()) {
        return out;  // a gap
    }
    out.valid = true;
    out.has_range = false;
    out.mean = value.value;
    out.low = value.value;
    out.high = value.value;
    return out;
}

bool zones(DerivedMetrics::Id id, const DisplayThresholds::Config &thresholds, bool units_c, Zones &out) {
    out = Zones{};
    switch (id) {
        case DerivedMetrics::DEW_POINT:
            rangeZones(thresholds.dew_point, !units_c, out);
            return true;
        case DerivedMetrics::ABS_HUMIDITY:
            rangeZones(thresholds.ah, false, out);
            return true;
        case DerivedMetrics::MOLD_RISK: {
            // The index is a whole number; each zone ends half way to the next.
            const float bounds[] = {kLowerOpen, 2.5f, 4.5f, 7.5f, kUpperOpen};
            const Tone tones[] = {Tone::Green, Tone::Yellow, Tone::Orange, Tone::Red};
            out.count = 4;
            for (uint8_t i = 0; i <= out.count; ++i) out.bounds[i] = bounds[i];
            for (uint8_t i = 0; i < out.count; ++i) out.tones[i] = tones[i];
            return true;
        }
        case DerivedMetrics::AQI: {
            // AirQualityEngine::bandFromScore: Excellent <= 25 and Good <= 50
            // are both green on the page, Moderate <= 75 yellow, Poor red.
            const float bounds[] = {kLowerOpen, 50.0f, 75.0f, kUpperOpen};
            const Tone tones[] = {Tone::Green, Tone::Yellow, Tone::Red};
            out.count = 3;
            for (uint8_t i = 0; i <= out.count; ++i) out.bounds[i] = bounds[i];
            for (uint8_t i = 0; i < out.count; ++i) out.tones[i] = tones[i];
            return true;
        }
        case DerivedMetrics::COUNT:
            break;
    }
    return false;
}

}  // namespace DerivedChart
