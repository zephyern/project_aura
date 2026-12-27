// SPDX-FileCopyrightText: 2025-2026 Volodymyr Papush (21CNCStudio)
// SPDX-License-Identifier: GPL-3.0-or-later
// GPL-3.0-or-later: https://www.gnu.org/licenses/gpl-3.0.html
// Want to use this code in a commercial product while keeping modifications proprietary?
// Purchase a Commercial License: see COMMERCIAL_LICENSE_SUMMARY.md

#include "web/WebChartsApiUtils.h"

#include <cmath>
#include <cstring>

#include "config/AppConfig.h"
#include "web/WebChartsUtils.h"
#include "web/WebDerivedCharts.h"

namespace WebChartsApiUtils {

namespace {

constexpr uint32_t kChartStepS = Config::CHART_HISTORY_STEP_MS / 1000UL;
// The largest group (five metrics) plus the outdoor line.
constexpr size_t kMaxSeries = 6;

bool history_latest_metric(const HistoryView &history,
                           ChartsHistory::Metric metric,
                           float &out_value) {
    if (!history.latestMetric(metric, out_value) || !std::isfinite(out_value)) {
        return false;
    }
    return true;
}

// Where a window's slots fall in the history: the first `missing_prefix`
// slots are before it starts, the rest are entries from `start_offset` on.
struct Frame {
    uint16_t window_points = 0;
    uint16_t missing_prefix = 0;
    uint16_t start_offset = 0;
};

// Everything of a /api/charts answer before its series: the shape fields,
// record_kind and timestamps, for `window_points` slots.
Frame fill_frame(ArduinoJson::JsonObject root, const HistoryView &history, const char *window_name,
                 uint16_t window_points, const char *group_name) {
    const uint16_t total_count = history.count();
    const uint16_t available = (total_count < window_points) ? total_count : window_points;
    const uint16_t missing_prefix = static_cast<uint16_t>(window_points - available);
    const uint16_t start_offset = static_cast<uint16_t>(total_count - available);

    const uint32_t latest_epoch = history.latestEpoch();
    const bool has_epoch = latest_epoch > Config::TIME_VALID_EPOCH;

    // The web chart shape is unchanged by flash schema v4 (outdoor temperature
    // is one more series while weather is on), so the API keeps reporting
    // version 3.
    root["schema_version"] = kWebChartSchemaVersion;
    root["value_semantics"] = "mean_with_labelled_legacy_snapshots";
    root["success"] = true;
    root["group"] = group_name;
    root["window"] = window_name;
    root["step_s"] = kChartStepS;
    root["points"] = window_points;
    root["available"] = available;

    auto kinds = root["record_kind"].to<ArduinoJson::JsonArray>();
    for (uint16_t i = 0; i < window_points; ++i) {
        ChartsHistory::Entry record;
        if (i < missing_prefix || !history.entryFromOldest(start_offset + i - missing_prefix, record)) {
            kinds.add(nullptr);
        } else kinds.add(record.kind == ChartsHistory::Summary ? "summary" :
                         record.kind == ChartsHistory::LegacySnapshot ? "snapshot" : "gap");
    }
    ArduinoJson::JsonArray timestamps = root["timestamps"].to<ArduinoJson::JsonArray>();
    for (uint16_t i = 0; i < window_points; ++i) {
        ChartsHistory::Entry record;
        if (i >= missing_prefix && history.entryFromOldest(start_offset + i - missing_prefix, record)) {
            if (record.start_epoch) timestamps.add(record.start_epoch); else timestamps.add(nullptr);
            continue;
        }
        if (!has_epoch) {
            timestamps.add(nullptr);
            continue;
        }
        const uint32_t back_steps = static_cast<uint32_t>(window_points - 1U - i);
        timestamps.add(latest_epoch - back_steps * kChartStepS);
    }
    return Frame{window_points, missing_prefix, start_offset};
}

} // namespace

void fillDerivedJson(ArduinoJson::JsonObject root, const HistoryView &history, const String &window_arg,
                     const DisplayThresholds::Config &thresholds) {
    const char *window_name = "3h";
    const uint16_t window_points = WebChartsUtils::chartWindowPoints(window_arg, window_name);
    const Frame frame = fill_frame(root, history, window_name, window_points, "derived");
    WebDerivedCharts::fillSeriesJson(root["series"].to<ArduinoJson::JsonArray>(), history, frame.window_points,
                                     frame.missing_prefix, frame.start_offset, thresholds);
}

void fillJson(ArduinoJson::JsonObject root,
              const HistoryView &history,
              const String &window_arg,
              const String &group_arg,
              const char *optional_gas_unit, bool include_statistics, bool include_outdoor) {
    const char *window_name = "3h";
    const uint16_t window_points = WebChartsUtils::chartWindowPoints(window_arg, window_name);

    const char *group_name = "core";
    const WebChartsUtils::ChartMetricSpec *group_metrics = nullptr;
    size_t group_count = 0;
    WebChartsUtils::chartGroupMetrics(group_arg, group_name, group_metrics, group_count);
    // Weather on (docs/WEATHER.md): the outdoor line goes on the temperature
    // chart, so the core group gets its series right after temperature.
    const WebChartsUtils::ChartMetricSpec *metrics[kMaxSeries] = {};
    size_t metric_count = 0;
    for (size_t i = 0; i < group_count && metric_count < kMaxSeries; ++i) {
        metrics[metric_count++] = &group_metrics[i];
        if (include_outdoor && group_metrics[i].metric == ChartsHistory::METRIC_TEMPERATURE &&
            metric_count < kMaxSeries) {
            metrics[metric_count++] = &WebChartsUtils::kChartOutdoorMetric;
        }
    }

    const Frame frame = fill_frame(root, history, window_name, window_points, group_name);
    const uint16_t missing_prefix = frame.missing_prefix;
    const uint16_t start_offset = frame.start_offset;

    ArduinoJson::JsonArray series = root["series"].to<ArduinoJson::JsonArray>();
    for (size_t i = 0; i < metric_count; ++i) {
        const WebChartsUtils::ChartMetricSpec &spec = *metrics[i];
        // History is canonical ppm; only the display API converts SEN0321 to ppb.
        const float scale = spec.metric == ChartsHistory::METRIC_OPTIONAL_GAS &&
                            optional_gas_unit && strcmp(optional_gas_unit, "ppb") == 0 ? 1000.0f : 1.0f;
        ArduinoJson::JsonObject entry = series.add<ArduinoJson::JsonObject>();
        entry["key"] = spec.key;
        entry["unit"] = spec.metric == ChartsHistory::METRIC_OPTIONAL_GAS && optional_gas_unit
                            ? optional_gas_unit
                            : spec.unit;

        float latest_value = 0.0f;
        if (history_latest_metric(history, spec.metric, latest_value)) {
            entry["latest"] = latest_value * scale;
        } else {
            entry["latest"] = nullptr;
        }

        ArduinoJson::JsonArray values = entry["values"].to<ArduinoJson::JsonArray>();
        ArduinoJson::JsonArray minima, maxima, counts, first, last;
        if (include_statistics) {
            minima = entry["min"].to<ArduinoJson::JsonArray>();
            maxima = entry["max"].to<ArduinoJson::JsonArray>();
            counts = entry["count"].to<ArduinoJson::JsonArray>();
            first = entry["first_second"].to<ArduinoJson::JsonArray>();
            last = entry["last_second"].to<ArduinoJson::JsonArray>();
        }
        for (uint16_t slot = 0; slot < window_points; ++slot) {
            ChartsHistory::Entry record;
            float chart_value = 0; bool chart_valid = false;
            const bool summary = include_statistics && slot >= missing_prefix &&
                history.metricValueFromOldest(start_offset + slot - missing_prefix, spec.metric, chart_value, chart_valid) && chart_valid &&
                history.entryFromOldest(start_offset + slot - missing_prefix, record) &&
                record.kind == ChartsHistory::Summary && (record.valid_mask & ChartsHistory::metricBit(spec.metric));
            if (summary) {
                minima.add(record.minimum[spec.metric] * scale); maxima.add(record.maximum[spec.metric] * scale);
                counts.add(record.samples[spec.metric]); first.add(record.first_second[spec.metric]);
                last.add(record.last_second[spec.metric]);
            } else if (include_statistics) {
                minima.add(nullptr); maxima.add(nullptr); counts.add(nullptr); first.add(nullptr); last.add(nullptr);
            }
            if (slot < missing_prefix) {
                values.add(nullptr);
                continue;
            }

            const uint16_t offset = static_cast<uint16_t>(start_offset + (slot - missing_prefix));
            float value = 0.0f;
            bool valid = false;
            if (!history.metricValueFromOldest(offset, spec.metric, value, valid) || !valid ||
                !std::isfinite(value)) {
                values.add(nullptr);
                continue;
            }
            values.add(value * scale);
        }
    }
}

void fillHistoryJson(ArduinoJson::JsonObject root, const HistoryView &history,
                     uint32_t after_epoch, uint16_t limit) {
    static_assert(kWebChartSchemaVersion == 3, "keep the export schema name in step");
    root["schema"] = "aura.history.v3";
    root["optional_gas_value_units"] = "ppm (O2: %Vol)";
    root["step_s"] = kChartStepS;
    root["success"] = true;
    auto records = root["records"].to<ArduinoJson::JsonArray>();
    if (limit == 0 || limit > 8) limit = 8;
    uint32_t cursor = after_epoch;
    bool more = false;
    for (uint16_t n = 0; n < history.count(); ++n) {
        ChartsHistory::Entry record;
        if (!history.entryFromOldest(n, record) || !record.start_epoch || record.start_epoch <= after_epoch) continue;
        if (!record.persisted || records.size() >= limit) { more = true; break; }
        auto item = records.add<ArduinoJson::JsonObject>();
        item["start"] = record.start_epoch;
        if (record.kind != ChartsHistory::LegacySnapshot) item["end"] = record.start_epoch + kChartStepS;
        item["kind"] = record.kind == ChartsHistory::Summary ? "summary" :
                       record.kind == ChartsHistory::LegacySnapshot ? "snapshot" : "gap";
        item["optional_gas_type"] = record.optional_gas_type;
        auto metrics = item["metrics"].to<ArduinoJson::JsonObject>();
        // Numeric metric IDs are fixed by the versioned schema, never by display order.
        for (int m = 0; m < ChartsHistory::kMetricCount; ++m) {
            if (!(record.valid_mask & (1U << m))) continue;
            // Outdoor temperature is on the web page's charts (Daniel, Dec 25
            // 2026, replacing plan Q9's device-only scope) through /api/charts
            // and /api/charts/long; this export keeps schema v3 without it
            // (docs/WEATHER.md).
            if (m == ChartsHistory::METRIC_OUTDOOR_TEMP) continue;
            char key[4]; snprintf(key, sizeof(key), "%d", m);
            auto metric = metrics[key].to<ArduinoJson::JsonObject>();
            metric[record.kind == ChartsHistory::Summary ? "mean" : "value"] = record.values[m];
            if (record.kind == ChartsHistory::Summary) {
                metric["min"] = record.minimum[m]; metric["max"] = record.maximum[m];
                metric["count"] = record.samples[m]; metric["first_second"] = record.first_second[m];
                metric["last_second"] = record.last_second[m];
            }
        }
        cursor = record.start_epoch;
    }
    root["next_after"] = cursor;
    root["has_more"] = more;
}

} // namespace WebChartsApiUtils
