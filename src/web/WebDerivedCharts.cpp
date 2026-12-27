// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "web/WebDerivedCharts.h"

#include <cmath>

#include "ui/DerivedChart.h"

namespace WebDerivedCharts {

namespace {

// Units as the device's chart tags write them (UiControllerGraphsDerived.cpp).
constexpr Spec kSpecs[] = {
    {DerivedMetrics::DEW_POINT, "C"},
    {DerivedMetrics::ABS_HUMIDITY, "g/m3"},
    {DerivedMetrics::MOLD_RISK, "idx"},
    {DerivedMetrics::AQI, "idx"},
};
constexpr size_t kSpecCount = sizeof(kSpecs) / sizeof(kSpecs[0]);
static_assert(kSpecCount == static_cast<size_t>(DerivedMetrics::kCount), "one web spec per derived reading");

const char *toneName(DerivedChart::Tone tone) {
    switch (tone) {
        case DerivedChart::Tone::Green: return "green";
        case DerivedChart::Tone::Yellow: return "yellow";
        case DerivedChart::Tone::Orange: return "orange";
        case DerivedChart::Tone::Red: return "red";
    }
    return "red"; // unreachable: every Tone is listed above
}

// The value of one entry, or false for a gap.
bool entryValue(const WebChartsApiUtils::HistoryView &history, uint16_t offset, DerivedMetrics::Id id,
                float &out) {
    ChartsHistory::Entry entry;
    if (!history.entryFromOldest(offset, entry)) return false;
    const DerivedMetrics::Value value = DerivedMetrics::fromEntry(entry, id);
    if (!value.ok() || !std::isfinite(value.value)) return false;
    out = value.value;
    return true;
}

}  // namespace

bool specAt(size_t index, const Spec *&out) {
    if (index >= kSpecCount) return false;
    out = &kSpecs[index];
    return true;
}

bool specForKey(const String &key, const Spec *&out) {
    for (const Spec &spec : kSpecs) {
        if (key == DerivedMetrics::key(spec.id)) {
            out = &spec;
            return true;
        }
    }
    return false;
}

bool fillZonesJson(ArduinoJson::JsonObject parent, DerivedMetrics::Id id,
                   const DisplayThresholds::Config &thresholds) {
    DerivedChart::Zones zones;
    if (!DerivedChart::zones(id, thresholds, true, zones)) return false;
    ArduinoJson::JsonObject out = parent["zones"].to<ArduinoJson::JsonObject>();
    ArduinoJson::JsonArray bounds = out["bounds"].to<ArduinoJson::JsonArray>();
    ArduinoJson::JsonArray tones = out["tones"].to<ArduinoJson::JsonArray>();
    for (uint8_t i = 0; i <= zones.count; ++i) {
        // The outer bounds are the open ends (far beyond any reading).
        if (i == 0 || i == zones.count) {
            bounds.add(nullptr);
        } else {
            bounds.add(zones.bounds[i]);
        }
    }
    for (uint8_t i = 0; i < zones.count; ++i) tones.add(toneName(zones.tones[i]));
    return true;
}

void fillSeriesJson(ArduinoJson::JsonArray series, const WebChartsApiUtils::HistoryView &history,
                    uint16_t window_points, uint16_t missing_prefix, uint16_t start_offset,
                    const DisplayThresholds::Config &thresholds) {
    const uint16_t total = history.count();
    for (const Spec &spec : kSpecs) {
        ArduinoJson::JsonObject entry = series.add<ArduinoJson::JsonObject>();
        entry["key"] = DerivedMetrics::key(spec.id);
        entry["unit"] = spec.unit;

        // The newest entry with a value, as latestMetric() gives a stored one.
        entry["latest"] = nullptr;
        for (uint16_t back = 0; back < total; ++back) {
            float value = 0.0f;
            if (entryValue(history, static_cast<uint16_t>(total - 1U - back), spec.id, value)) {
                entry["latest"] = value;
                break;
            }
        }

        ArduinoJson::JsonArray values = entry["values"].to<ArduinoJson::JsonArray>();
        for (uint16_t slot = 0; slot < window_points; ++slot) {
            float value = 0.0f;
            if (slot >= missing_prefix &&
                entryValue(history, static_cast<uint16_t>(start_offset + (slot - missing_prefix)), spec.id, value)) {
                values.add(value);
            } else {
                values.add(nullptr);
            }
        }
        // Every id in kSpecs has zones (DerivedChart::zones).
        fillZonesJson(entry, spec.id, thresholds);
    }
}

}  // namespace WebDerivedCharts
