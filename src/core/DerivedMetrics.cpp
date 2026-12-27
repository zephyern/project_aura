// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/DerivedMetrics.h"

#include <cmath>

#include "config/AppData.h"
#include "core/AirQualityEngine.h"
#include "core/MathUtils.h"

namespace DerivedMetrics {
namespace {

bool has(const ChartsHistory::Entry &entry, ChartsHistory::Metric metric) {
    return (entry.valid_mask & ChartsHistory::metricBit(metric)) != 0 && std::isfinite(entry.values[metric]);
}

Value make(float value) {
    Value out;
    if (!std::isfinite(value)) {
        out.status = Status::OutOfRange;
        return out;
    }
    out.status = Status::Ok;
    out.value = value;
    return out;
}

Value missing() {
    Value out;
    out.status = Status::MissingInput;
    return out;
}

Value aqi(const ChartsHistory::Entry &entry) {
    SensorData data;
    const auto take = [&](ChartsHistory::Metric metric, float &value, bool &valid) {
        if (!has(entry, metric)) return;
        value = entry.values[metric];
        valid = true;
    };
    const auto take_int = [&](ChartsHistory::Metric metric, int &value, bool &valid) {
        if (!has(entry, metric)) return;
        value = static_cast<int>(lroundf(entry.values[metric]));
        valid = true;
    };
    take(ChartsHistory::METRIC_PM05, data.pm05, data.pm05_valid);
    take(ChartsHistory::METRIC_PM1, data.pm1, data.pm1_valid);
    take(ChartsHistory::METRIC_PM25, data.pm25, data.pm25_valid);
    take(ChartsHistory::METRIC_PM4, data.pm4, data.pm4_valid);
    take(ChartsHistory::METRIC_PM10, data.pm10, data.pm10_valid);
    take_int(ChartsHistory::METRIC_CO2, data.co2, data.co2_valid);
    take_int(ChartsHistory::METRIC_VOC, data.voc_index, data.voc_valid);
    take_int(ChartsHistory::METRIC_NOX, data.nox_index, data.nox_valid);
    take(ChartsHistory::METRIC_HCHO, data.hcho, data.hcho_valid);
    // The history records CO only while a CO sensor is fitted.
    take(ChartsHistory::METRIC_CO, data.co_ppm, data.co_valid);
    data.co_sensor_present = data.co_valid;
    const AirQualityEngine::Result result = AirQualityEngine::evaluate(data, false);
    if (!result.valid) return missing();
    return make(static_cast<float>(result.score));
}

}  // namespace

bool idForMetric(int metric_id, Id &out) {
    if (metric_id < kFirstMetricId || metric_id >= kLongMetricCount) return false;
    out = static_cast<Id>(metric_id - kFirstMetricId);
    return true;
}

const char *key(Id id) {
    switch (id) {
        case DEW_POINT: return "dew_point";
        case ABS_HUMIDITY: return "abs_humidity";
        case MOLD_RISK: return "mold_risk";
        case AQI: return "aqi";
        case COUNT: break;
    }
    return nullptr;
}

Value fromEntry(const ChartsHistory::Entry &entry, Id id) {
    if (id == AQI) return aqi(entry);
    if (id != DEW_POINT && id != ABS_HUMIDITY && id != MOLD_RISK) return Value{};
    if (!has(entry, ChartsHistory::METRIC_TEMPERATURE) || !has(entry, ChartsHistory::METRIC_HUMIDITY)) {
        return missing();
    }
    const float temp_c = entry.values[ChartsHistory::METRIC_TEMPERATURE];
    const float rh = entry.values[ChartsHistory::METRIC_HUMIDITY];
    switch (id) {
        case DEW_POINT: return make(MathUtils::compute_dew_point_c(temp_c, rh));
        case ABS_HUMIDITY: return make(MathUtils::compute_absolute_humidity_gm3(temp_c, rh));
        case MOLD_RISK: {
            const int risk = MathUtils::compute_mold_risk_index(temp_c, rh);
            if (risk < 0) return make(NAN);
            return make(static_cast<float>(risk));
        }
        default: break;
    }
    return Value{};
}

}  // namespace DerivedMetrics
