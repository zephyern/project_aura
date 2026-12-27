// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "web/WebLongChartsHandlers.h"

#include <ArduinoJson.h>
#include <string.h>
#include <time.h>

#include "config/ChartsSettings.h"
#include "core/Logger.h"
#include "core/ChartsRuntimeState.h"
#include "core/DerivedMetrics.h"
#include "drivers/DfrOptionalGasSensor.h"
#include "modules/ChartsHistory.h"
#include "modules/DisplayThresholds.h"
#include "modules/LongHistory.h"
#include "modules/StorageManager.h"
#include "ui/LongChartLoad.h"
#include "web/WebDerivedCharts.h"
#include "web/WebLongChartsApiUtils.h"
#include "web/WebOutdoorCharts.h"
#include "web/WebResponseUtils.h"

namespace {

void send_json(WebRequest &server, int status_code, ArduinoJson::JsonDocument &doc) {
    String json;
    serializeJson(doc, json);
    WebResponseUtils::sendNoStoreHeaders(server);
    server.send(status_code, "application/json", json);
}

void send_error(WebRequest &server, int status_code, const char *message) {
    ArduinoJson::JsonDocument doc;
    ArduinoJson::JsonObject root = doc.to<ArduinoJson::JsonObject>();
    root["success"] = false;
    root["error"] = message;
    send_json(server, status_code, doc);
}

void send_failure(WebRequest &server, const WebLongChartsApiUtils::Failure &failure,
                  const WebLongChartsApiUtils::Periods *periods) {
    ArduinoJson::JsonDocument doc;
    WebLongChartsApiUtils::fillFailureJson(doc.to<ArduinoJson::JsonObject>(), failure, periods);
    send_json(server, failure.http_status, doc);
}

} // namespace

namespace WebLongChartsHandlers {

void handleData(WebHandlerContext &context, bool ota_busy, const char *ota_busy_json) {
    WebRequest *server = context.server;
    if (!server) return;
    if (ota_busy) {
        WebResponseUtils::sendNoStoreHeaders(*server);
        server->send(503, "application/json", ota_busy_json);
        return;
    }
    if (!context.storage || !context.charts_runtime || !context.weather) {
        send_error(*server, 503, "Storage, charts or weather unavailable");
        return;
    }
    // charts.derived_enabled (off by default): the derived readings are
    // metrics only while it is on (web/WebDerivedCharts.h).
    const bool derived_on = context.storage->config().charts.derived_enabled;
    const WebLongChartsApiUtils::ParseResult parsed =
        WebLongChartsApiUtils::parseRequest(server->arg("range"), server->arg("metric"), server->arg("period"),
                                            WebOutdoorCharts::on(*context.weather), derived_on);
    if (!parsed.ok) {
        send_error(*server, 400, parsed.error);
        return;
    }
    if (parsed.request.derived && !context.display_thresholds) {
        send_error(*server, 503, "Display thresholds unavailable for the derived charts");
        return;
    }
    // Each web chart follows its device switch.
    const LongChartLoad::Range range = parsed.request.range;
    const ChartsSettings::Values &charts = context.storage->config().charts;
    const bool enabled = range == LongChartLoad::Range::Month  ? charts.month_enabled
                         : range == LongChartLoad::Range::Year ? charts.year_enabled
                                                               : charts.lifetime_enabled;
    if (!enabled) {
        send_failure(*server, WebLongChartsApiUtils::rangeOff(range), nullptr);
        return;
    }
    // Set only when the history log is on (WebContext.h).
    if (!context.long_history) {
        send_failure(*server, WebLongChartsApiUtils::loadFailure(LongChartLoad::Status::HistoryOff), nullptr);
        return;
    }
    const LongHistory &history = *context.long_history;
    const time_t now = time(nullptr);
    ChartPeriod::Navigator nav;
    uint32_t first = 0;
    if (!LongChartLoad::navigator(range, history, now, nav, first)) {
        send_failure(*server, WebLongChartsApiUtils::clockNotSet(), nullptr);
        return;
    }
    const WebLongChartsApiUtils::Periods periods{nav.oldest, nav.latest};
    const int32_t period = parsed.request.latest ? nav.latest : parsed.request.period;
    if (period < nav.oldest || period > nav.latest) {
        send_failure(*server, WebLongChartsApiUtils::noSuchPeriod(range), &periods);
        return;
    }

    LongChartSeries::Layout layout;
    if (!LongChartLoad::layout(range, period, first, now, layout)) {
        LOGE("Web", "no time span for %s %ld", LongChartLoad::name(range), static_cast<long>(period));
        send_failure(*server, WebLongChartsApiUtils::loadFailure(LongChartLoad::Status::Unreadable), &periods);
        return;
    }
    // What is read and how it is shown: a derived reading's column has no
    // source, as on the device (UiControllerLongCharts.cpp, docs/LONG_HISTORY.md);
    // for a stored metric, the units of /api/charts: history is canonical
    // ppm, a SEN0321 shows ppb.
    LongChartLoad::Metric metric;
    const char *key = "";
    const char *unit = "";
    float scale = 1.0f;
    if (parsed.request.derived) {
        const WebDerivedCharts::Spec &spec = *parsed.request.derived;
        metric = LongChartLoad::Metric{DerivedMetrics::metricId(spec.id), false, 0};
        key = DerivedMetrics::key(spec.id);
        unit = spec.unit;
    } else {
        const WebChartsUtils::ChartMetricSpec &spec = *parsed.request.metric;
        const bool gas = spec.metric == ChartsHistory::METRIC_OPTIONAL_GAS;
        const uint8_t source =
            ChartsHistory::chartSourceFor(spec.metric, context.charts_runtime->optionalGasType());
        metric = LongChartLoad::Metric{spec.metric, ChartsHistory::metricHasSource(spec.metric), source};
        key = spec.key;
        unit = gas ? DfrOptionalGasSensor::unitForType(static_cast<DfrOptionalGasSensor::OptionalGasType>(source))
                   : spec.unit;
        scale = gas && unit && strcmp(unit, "ppb") == 0 ? 1000.0f : 1.0f;
    }
    LongChartLoad::Chart chart;
    const LongChartLoad::Status status =
        LongChartLoad::load(range, history, LongHistory::ChartCaller::Web, layout, metric, chart);
    if (status != LongChartLoad::Status::Ready) {
        send_failure(*server, WebLongChartsApiUtils::loadFailure(status), &periods);
        return;
    }
    ArduinoJson::JsonDocument doc;
    ArduinoJson::JsonObject root = doc.to<ArduinoJson::JsonObject>();
    WebLongChartsApiUtils::fillChartJson(root, range, key, unit, scale, period, periods, chart);
    if (parsed.request.derived) {
        WebDerivedCharts::fillZonesJson(root, parsed.request.derived->id, context.display_thresholds->snapshot());
    }
    send_json(*server, 200, doc);
}

} // namespace WebLongChartsHandlers
