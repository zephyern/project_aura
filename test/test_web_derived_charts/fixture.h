// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

// A small ChartsHistory for the derived-readings web tests: a summary entry
// with every climate and air input, a gap, an entry without humidity, a
// legacy snapshot, and a summary whose temperature and humidity the dew point
// formula refuses (humidity 0).

#pragma once

#include <math.h>

#include <vector>

#include "config/AppConfig.h"
#include "web/WebChartsApiUtils.h"

namespace DerivedWebFixture {

inline ChartsHistory::Entry summary(uint32_t start, std::initializer_list<std::pair<ChartsHistory::Metric, float>> values) {
    ChartsHistory::Entry e;
    e.start_epoch = start;
    e.kind = ChartsHistory::Summary;
    e.persisted = true;
    for (const auto &v : values) {
        e.values[v.first] = v.second;
        e.minimum[v.first] = v.second - 1.0f;
        e.maximum[v.first] = v.second + 1.0f;
        e.samples[v.first] = 30;
        e.first_second[v.first] = 2;
        e.last_second[v.first] = 297;
        e.valid_mask |= ChartsHistory::metricBit(v.first);
    }
    return e;
}

class History final : public WebChartsApiUtils::HistoryView {
public:
    std::vector<ChartsHistory::Entry> entries;
    uint32_t latest_epoch = 0;

    bool entryFromOldest(uint16_t offset, ChartsHistory::Entry &out) const override {
        if (offset >= entries.size()) return false;
        out = entries[offset];
        return true;
    }
    uint16_t count() const override { return static_cast<uint16_t>(entries.size()); }
    uint32_t latestEpoch() const override { return latest_epoch; }
    bool latestMetric(ChartsHistory::Metric metric, float &out_value) const override {
        for (auto it = entries.rbegin(); it != entries.rend(); ++it) {
            if (it->valid_mask & ChartsHistory::metricBit(metric)) {
                out_value = it->values[metric];
                return true;
            }
        }
        return false;
    }
    bool metricValueFromOldest(uint16_t offset, ChartsHistory::Metric metric, float &value,
                               bool &valid) const override {
        if (offset >= entries.size()) return false;
        value = entries[offset].values[metric];
        valid = (entries[offset].valid_mask & ChartsHistory::metricBit(metric)) != 0;
        return true;
    }
};

inline History history() {
    constexpr uint32_t step = Config::CHART_HISTORY_STEP_MS / 1000UL;
    const uint32_t t0 = static_cast<uint32_t>(Config::TIME_VALID_EPOCH) + 86400U;
    History h;
    h.entries.push_back(summary(t0, {{ChartsHistory::METRIC_CO2, 612.0f},
                                     {ChartsHistory::METRIC_TEMPERATURE, 22.4f},
                                     {ChartsHistory::METRIC_HUMIDITY, 48.0f},
                                     {ChartsHistory::METRIC_PRESSURE, 1012.5f},
                                     {ChartsHistory::METRIC_PM25, 8.5f},
                                     {ChartsHistory::METRIC_PM10, 12.0f},
                                     {ChartsHistory::METRIC_VOC, 110.0f},
                                     {ChartsHistory::METRIC_NOX, 2.0f},
                                     {ChartsHistory::METRIC_HCHO, 21.0f}}));
    ChartsHistory::Entry gap;
    gap.start_epoch = t0 + step;
    gap.kind = ChartsHistory::Gap;
    gap.persisted = true;
    h.entries.push_back(gap);
    h.entries.push_back(summary(t0 + 2 * step, {{ChartsHistory::METRIC_CO2, 640.0f},
                                                {ChartsHistory::METRIC_TEMPERATURE, 22.9f},
                                                {ChartsHistory::METRIC_PM25, 31.0f}}));
    ChartsHistory::Entry snapshot;
    snapshot.start_epoch = t0 + 3 * step;
    snapshot.kind = ChartsHistory::LegacySnapshot;
    snapshot.persisted = true;
    snapshot.values[ChartsHistory::METRIC_TEMPERATURE] = 23.1f;
    snapshot.values[ChartsHistory::METRIC_HUMIDITY] = 52.0f;
    snapshot.valid_mask = ChartsHistory::metricBit(ChartsHistory::METRIC_TEMPERATURE) |
                          ChartsHistory::metricBit(ChartsHistory::METRIC_HUMIDITY);
    h.entries.push_back(snapshot);
    h.entries.push_back(summary(t0 + 4 * step, {{ChartsHistory::METRIC_TEMPERATURE, 21.0f},
                                                {ChartsHistory::METRIC_HUMIDITY, 0.0f},
                                                {ChartsHistory::METRIC_OUTDOOR_TEMP, 4.5f}}));
    h.latest_epoch = t0 + 4 * step;
    return h;
}

}  // namespace DerivedWebFixture
