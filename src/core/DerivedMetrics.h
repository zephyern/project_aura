// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdint.h>

#include "modules/ChartsHistory.h"

// Readings the device works out from other sensors: dew point, absolute
// humidity, mold risk and the air quality index (docs/CHARTS_HISTORY.md,
// "Derived readings"). They are never stored in ChartsHistory: a 1h/3h/24h
// chart calculates each point from one saved five-minute entry when it is
// drawn, with the same formulas the sensor pages use for the live value
// (core/MathUtils.h, core/AirQualityEngine). The long-term SD log saves them
// as their own columns (docs/LONG_HISTORY.md).
namespace DerivedMetrics {

enum Id : uint8_t {
    DEW_POINT,     // degrees C (MathUtils::compute_dew_point_c)
    ABS_HUMIDITY,  // g/m3 (MathUtils::compute_absolute_humidity_gm3)
    MOLD_RISK,     // index 0..10 (MathUtils::compute_mold_risk_index)
    AQI,           // score 0..100 (AirQualityEngine::evaluate)
    COUNT
};
constexpr int kCount = COUNT;

// Chart and long-term history metric ids: the derived readings follow the
// ChartsHistory metrics, so id 15 is the dew point and 18 the AQI.
constexpr int kFirstMetricId = ChartsHistory::kMetricCount;
constexpr int kLongMetricCount = ChartsHistory::kMetricCount + kCount;

constexpr int metricId(Id id) { return kFirstMetricId + static_cast<int>(id); }
// False (and `out` unchanged) if `metric_id` is not a derived reading.
bool idForMetric(int metric_id, Id &out);

// Column key in the long-term history files (as DailyExtremaHistory::metricDef
// gives for the stored metrics): dew_point, abs_humidity, mold_risk, aqi.
const char *key(Id id);

enum class Status : uint8_t {
    Ok,
    MissingInput, // an input reading is not in the entry (its valid bit is clear)
    OutOfRange,   // the formula refused the inputs (for example humidity 0)
    BadId,
};
struct Value {
    Status status = Status::BadId;
    float value = 0.0f; // meaningful only when status is Ok
    bool ok() const { return status == Status::Ok; }
};

// The reading for one five-minute entry, from the entry's means of the
// readings whose valid bit is set. Dew point, absolute humidity and mold risk
// need temperature and humidity. The AQI runs the author's engine on PM0.5,
// PM1, PM2.5, PM4, PM10, CO2, VOC, NOx, HCHO and CO, each only if present; it
// is MissingInput when none of them gives a score. CO2, VOC and NOx means are
// rounded to the whole numbers the engine takes. gas_warmup is false: the
// history never records VOC or NOx during the gas sensor's warmup
// (ChartsHistory::update).
Value fromEntry(const ChartsHistory::Entry &entry, Id id);

}  // namespace DerivedMetrics
