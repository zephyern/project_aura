#include <unity.h>

#include <ArduinoJson.h>

#include "ui/ChartPeriod.h"
#include "ui/DerivedChart.h"
#include "ui/UiStrings.h"
#include "web/WebLongChartsApiUtils.h"

namespace {

LongChartLoad::Chart twoSlotChart() {
    LongChartLoad::Chart chart;
    chart.line_grid = LongChartSeries::Grid{1000, 10800, 2};
    chart.band_grid = LongChartSeries::Grid{1000, 86400, 2};
    ChartPlot::Sample filled;
    filled.valid = true;
    filled.has_range = true;
    filled.mean = 2.0f;
    filled.low = 1.0f;
    filled.high = 3.0f;
    chart.line = {filled, ChartPlot::Sample{}};
    chart.band = {filled, ChartPlot::Sample{}};
    LongChartSeries::Span span;
    span.valid = true;
    span.start = 1000;
    span.end = 1000 + 90000;
    chart.band_spans = {span, LongChartSeries::Span{}};
    return chart;
}

} // namespace

void setUp() {}
void tearDown() {}

void test_parse_accepts_month_metric_and_period() {
    WebLongChartsApiUtils::ParseResult r = WebLongChartsApiUtils::parseRequest("month", "co2", "-3", false, false);
    TEST_ASSERT_TRUE(r.ok);
    TEST_ASSERT_EQUAL_STRING("co2", r.request.metric->key);
    TEST_ASSERT_FALSE(r.request.latest);
    TEST_ASSERT_EQUAL_INT32(-3, r.request.period);
    r = WebLongChartsApiUtils::parseRequest("month", "pm4", "latest", false, false);
    TEST_ASSERT_TRUE(r.ok);
    TEST_ASSERT_TRUE(r.request.latest);
    TEST_ASSERT_EQUAL_INT(ChartsHistory::METRIC_PM4, r.request.metric->metric);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(LongChartLoad::Range::Month), static_cast<int>(r.request.range));
    r = WebLongChartsApiUtils::parseRequest("year", "temperature", "0", false, false);
    TEST_ASSERT_TRUE(r.ok);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(LongChartLoad::Range::Year), static_cast<int>(r.request.range));
    TEST_ASSERT_EQUAL_INT32(0, r.request.period);
    r = WebLongChartsApiUtils::parseRequest("lifetime", "co2", "latest", false, false);
    TEST_ASSERT_TRUE(r.ok);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(LongChartLoad::Range::Lifetime), static_cast<int>(r.request.range));
    TEST_ASSERT_TRUE(r.request.latest);
}

void test_parse_refuses_bad_arguments() {
    TEST_ASSERT_FALSE(WebLongChartsApiUtils::parseRequest("week", "co2", "1", false, false).ok);
    TEST_ASSERT_FALSE(WebLongChartsApiUtils::parseRequest("month", "dust", "1", false, false).ok);
    TEST_ASSERT_FALSE(WebLongChartsApiUtils::parseRequest("month", "co2", "", false, false).ok);
    TEST_ASSERT_FALSE(WebLongChartsApiUtils::parseRequest("month", "co2", "-", false, false).ok);
    TEST_ASSERT_FALSE(WebLongChartsApiUtils::parseRequest("month", "co2", "--3", false, false).ok);
    TEST_ASSERT_FALSE(WebLongChartsApiUtils::parseRequest("month", "co2", "+1", false, false).ok);
    TEST_ASSERT_FALSE(WebLongChartsApiUtils::parseRequest("month", "co2", "-1a", false, false).ok);
    TEST_ASSERT_FALSE(WebLongChartsApiUtils::parseRequest("month", "co2", "-1234567890", false, false).ok);
    TEST_ASSERT_EQUAL_STRING("Invalid period (0, -1, -2, ... or latest)",
                             WebLongChartsApiUtils::parseRequest("month", "co2", "12a", false, false).error);
}

// "outdoor_temp" is a metric only while weather is on (docs/WEATHER.md);
// off, it is refused like any unknown key, as before.
void test_parse_knows_outdoor_temperature_only_while_weather_is_on() {
    TEST_ASSERT_FALSE(WebLongChartsApiUtils::parseRequest("month", "outdoor_temp", "latest", false, false).ok);
    TEST_ASSERT_EQUAL_STRING("Unknown metric",
                             WebLongChartsApiUtils::parseRequest("month", "outdoor_temp", "latest", false, false).error);
    WebLongChartsApiUtils::ParseResult r = WebLongChartsApiUtils::parseRequest("year", "outdoor_temp", "-1", true, false);
    TEST_ASSERT_TRUE(r.ok);
    TEST_ASSERT_EQUAL_INT(ChartsHistory::METRIC_OUTDOOR_TEMP, r.request.metric->metric);
    TEST_ASSERT_EQUAL_STRING("C", r.request.metric->unit);
    TEST_ASSERT_TRUE(WebLongChartsApiUtils::parseRequest("month", "co2", "latest", true, false).ok);
    // The source rule the device uses for its own charts.
    TEST_ASSERT_TRUE(ChartsHistory::metricHasSource(ChartsHistory::METRIC_OUTDOOR_TEMP));
    TEST_ASSERT_TRUE(ChartsHistory::metricHasSource(ChartsHistory::METRIC_OPTIONAL_GAS));
    TEST_ASSERT_FALSE(ChartsHistory::metricHasSource(ChartsHistory::METRIC_TEMPERATURE));
    TEST_ASSERT_EQUAL_UINT8(ChartsHistory::OUTDOOR_SOURCE_API,
                            ChartsHistory::chartSourceFor(ChartsHistory::METRIC_OUTDOOR_TEMP, 7));
    TEST_ASSERT_EQUAL_UINT8(7, ChartsHistory::chartSourceFor(ChartsHistory::METRIC_OPTIONAL_GAS, 7));
    TEST_ASSERT_EQUAL_UINT8(0, ChartsHistory::chartSourceFor(ChartsHistory::METRIC_CO2, 7));
}

// The page shows the device's own messages, in English.
void test_failures_carry_the_device_messages() {
    UiStrings::setLanguage(UiStrings::Language::DE);
    const WebLongChartsApiUtils::Failure off =
        WebLongChartsApiUtils::loadFailure(LongChartLoad::Status::HistoryOff);
    TEST_ASSERT_EQUAL_INT(503, off.http_status);
    TEST_ASSERT_EQUAL_STRING("off", off.status);
    TEST_ASSERT_EQUAL_STRING("Long-term history is off", off.message);
    const WebLongChartsApiUtils::Failure no_card = WebLongChartsApiUtils::loadFailure(LongChartLoad::Status::NoCard);
    TEST_ASSERT_EQUAL_STRING("no_card", no_card.status);
    TEST_ASSERT_EQUAL_STRING(UiStrings::englishText(UiStrings::TextId::MsgStorageNoCard), no_card.message);
    const WebLongChartsApiUtils::Failure bad = WebLongChartsApiUtils::loadFailure(LongChartLoad::Status::Unreadable);
    TEST_ASSERT_EQUAL_INT(500, bad.http_status);
    TEST_ASSERT_EQUAL_STRING("History could not be read", bad.message);
    TEST_ASSERT_EQUAL_STRING("busy", WebLongChartsApiUtils::loadFailure(LongChartLoad::Status::Busy).status);
    TEST_ASSERT_EQUAL_STRING("Clock not set", WebLongChartsApiUtils::clockNotSet().message);
    TEST_ASSERT_EQUAL_STRING("No such 12-month window in the long-term history",
                             WebLongChartsApiUtils::noSuchPeriod(LongChartLoad::Range::Year).message);
    TEST_ASSERT_EQUAL_STRING("No such 30-day window in the long-term history",
                             WebLongChartsApiUtils::noSuchPeriod(LongChartLoad::Range::Month).message);
    UiStrings::setLanguage(UiStrings::Language::EN);

    ArduinoJson::JsonDocument doc;
    const WebLongChartsApiUtils::Periods periods{-3, 0};
    WebLongChartsApiUtils::fillFailureJson(doc.to<ArduinoJson::JsonObject>(), off, &periods);
    TEST_ASSERT_FALSE(doc["success"].as<bool>());
    TEST_ASSERT_EQUAL_STRING("off", doc["status"].as<const char *>());
    TEST_ASSERT_EQUAL_INT32(-3, doc["oldest"].as<int32_t>());
    ArduinoJson::JsonDocument bare;
    WebLongChartsApiUtils::fillFailureJson(bare.to<ArduinoJson::JsonObject>(), off, nullptr);
    TEST_ASSERT_TRUE(bare["oldest"].isNull());
}

void test_month_json_has_line_band_and_gaps() {
    const WebChartsUtils::ChartMetricSpec *spec = nullptr;
    TEST_ASSERT_TRUE(WebChartsUtils::chartMetricForKey("optional_gas", false, spec));
    const int32_t period = 0;
    ChartPeriod::Window window;
    window.first_day = 20261129U;
    window.last_day = 20261228U;
    ArduinoJson::JsonDocument doc;
    WebLongChartsApiUtils::fillChartJson(doc.to<ArduinoJson::JsonObject>(), LongChartLoad::Range::Month, spec->key,
                                         "ppb", 1000.0f, period, &window,
                                         WebLongChartsApiUtils::Periods{period - 1, period}, twoSlotChart());
    TEST_ASSERT_TRUE(doc["success"].as<bool>());
    TEST_ASSERT_EQUAL_STRING("month", doc["range"].as<const char *>());
    TEST_ASSERT_EQUAL_STRING("optional_gas", doc["metric"].as<const char *>());
    TEST_ASSERT_EQUAL_STRING("ppb", doc["unit"].as<const char *>());
    TEST_ASSERT_EQUAL_UINT32(20261129U, doc["first_day"].as<uint32_t>());
    TEST_ASSERT_EQUAL_UINT32(20261228U, doc["last_day"].as<uint32_t>());
    TEST_ASSERT_TRUE(doc["year"].isNull());
    TEST_ASSERT_EQUAL_INT32(period - 1, doc["oldest"].as<int32_t>());
    TEST_ASSERT_EQUAL_UINT32(10800, doc["line"]["slot_seconds"].as<uint32_t>());
    TEST_ASSERT_EQUAL_FLOAT(2000.0f, doc["line"]["mean"][0].as<float>());
    TEST_ASSERT_EQUAL_FLOAT(1000.0f, doc["line"]["min"][0].as<float>());
    TEST_ASSERT_EQUAL_FLOAT(3000.0f, doc["line"]["max"][0].as<float>());
    TEST_ASSERT_TRUE(doc["line"]["mean"][1].isNull());
    TEST_ASSERT_EQUAL_FLOAT(1000.0f, doc["band"]["min"][0].as<float>());
    TEST_ASSERT_EQUAL_UINT32(91000, doc["band"]["span_end"][0].as<uint32_t>());
    TEST_ASSERT_TRUE(doc["band"]["max"][1].isNull());
    TEST_ASSERT_TRUE(doc["band"]["span_start"][1].isNull());
}

void test_year_json_names_the_window_days() {
    const WebChartsUtils::ChartMetricSpec *spec = nullptr;
    TEST_ASSERT_TRUE(WebChartsUtils::chartMetricForKey("temperature", false, spec));
    ChartPeriod::Window window;
    window.first_day = 20241229U;
    window.last_day = 20251228U;
    ArduinoJson::JsonDocument doc;
    WebLongChartsApiUtils::fillChartJson(doc.to<ArduinoJson::JsonObject>(), LongChartLoad::Range::Year, spec->key,
                                         "C", 1.0f, -1, &window, WebLongChartsApiUtils::Periods{-1, 0},
                                         twoSlotChart());
    TEST_ASSERT_EQUAL_STRING("year", doc["range"].as<const char *>());
    TEST_ASSERT_EQUAL_INT32(-1, doc["period"].as<int32_t>());
    TEST_ASSERT_EQUAL_UINT32(20241229U, doc["first_day"].as<uint32_t>());
    TEST_ASSERT_EQUAL_UINT32(20251228U, doc["last_day"].as<uint32_t>());
    TEST_ASSERT_EQUAL_FLOAT(2.0f, doc["line"]["mean"][0].as<float>());
}

void test_lifetime_json_has_no_window_days() {
    const WebChartsUtils::ChartMetricSpec *spec = nullptr;
    TEST_ASSERT_TRUE(WebChartsUtils::chartMetricForKey("co2", false, spec));
    ArduinoJson::JsonDocument doc;
    WebLongChartsApiUtils::fillChartJson(doc.to<ArduinoJson::JsonObject>(), LongChartLoad::Range::Lifetime, spec->key,
                                         "ppm", 1.0f, 0, nullptr, WebLongChartsApiUtils::Periods{0, 0}, twoSlotChart());
    TEST_ASSERT_EQUAL_STRING("lifetime", doc["range"].as<const char *>());
    TEST_ASSERT_EQUAL_INT32(0, doc["period"].as<int32_t>());
    TEST_ASSERT_TRUE(doc["first_day"].isNull());
    TEST_ASSERT_TRUE(doc["last_day"].isNull());
    TEST_ASSERT_EQUAL_FLOAT(2.0f, doc["line"]["mean"][0].as<float>());
}

// charts.derived_enabled: the four derived readings are metrics only while it
// is on; off, each is refused as an unknown key, exactly as before.
void test_parse_knows_derived_readings_only_while_their_switch_is_on() {
    const char *keys[] = {"dew_point", "abs_humidity", "mold_risk", "aqi"};
    const DerivedMetrics::Id ids[] = {DerivedMetrics::DEW_POINT, DerivedMetrics::ABS_HUMIDITY,
                                      DerivedMetrics::MOLD_RISK, DerivedMetrics::AQI};
    for (int i = 0; i < 4; ++i) {
        const WebLongChartsApiUtils::ParseResult off =
            WebLongChartsApiUtils::parseRequest("month", keys[i], "latest", true, false);
        TEST_ASSERT_FALSE(off.ok);
        TEST_ASSERT_EQUAL_STRING("Unknown metric", off.error);
        const WebLongChartsApiUtils::ParseResult on =
            WebLongChartsApiUtils::parseRequest("year", keys[i], "2026", false, true);
        TEST_ASSERT_TRUE(on.ok);
        TEST_ASSERT_NULL(on.request.metric);
        TEST_ASSERT_NOT_NULL(on.request.derived);
        TEST_ASSERT_EQUAL_INT(ids[i], on.request.derived->id);
        TEST_ASSERT_EQUAL_STRING(keys[i], DerivedMetrics::key(on.request.derived->id));
    }
    // The stored metrics are unchanged with the switch on.
    const WebLongChartsApiUtils::ParseResult co2 = WebLongChartsApiUtils::parseRequest("month", "co2", "1", false, true);
    TEST_ASSERT_TRUE(co2.ok);
    TEST_ASSERT_NULL(co2.request.derived);
    TEST_ASSERT_EQUAL_INT(ChartsHistory::METRIC_CO2, co2.request.metric->metric);
    TEST_ASSERT_FALSE(WebLongChartsApiUtils::parseRequest("month", "dust", "1", false, true).ok);
}

// A derived Month answer: the key and unit the device tags with, and the
// zones the device draws (DerivedChart::zones, dew point in C).
void test_derived_month_json_carries_the_device_zones() {
    const WebDerivedCharts::Spec *spec = nullptr;
    TEST_ASSERT_TRUE(WebDerivedCharts::specForKey("mold_risk", spec));
    const int32_t period = 0;
    ChartPeriod::Window window;
    window.first_day = 20261129U;
    window.last_day = 20261228U;
    ArduinoJson::JsonDocument doc;
    ArduinoJson::JsonObject root = doc.to<ArduinoJson::JsonObject>();
    WebLongChartsApiUtils::fillChartJson(root, LongChartLoad::Range::Month, DerivedMetrics::key(spec->id), spec->unit,
                                         1.0f, period, &window, WebLongChartsApiUtils::Periods{period, period},
                                         twoSlotChart());
    const DisplayThresholds::Config thresholds = DisplayThresholds::defaults();
    TEST_ASSERT_TRUE(WebDerivedCharts::fillZonesJson(root, spec->id, thresholds));
    TEST_ASSERT_EQUAL_STRING("mold_risk", doc["metric"].as<const char *>());
    TEST_ASSERT_EQUAL_STRING("idx", doc["unit"].as<const char *>());
    TEST_ASSERT_EQUAL_FLOAT(2.0f, doc["line"]["mean"][0].as<float>());
    DerivedChart::Zones zones;
    TEST_ASSERT_TRUE(DerivedChart::zones(DerivedMetrics::MOLD_RISK, thresholds, true, zones));
    TEST_ASSERT_EQUAL_UINT(zones.count + 1U, doc["zones"]["bounds"].size());
    TEST_ASSERT_EQUAL_UINT(zones.count, doc["zones"]["tones"].size());
    TEST_ASSERT_TRUE(doc["zones"]["bounds"][0].isNull());
    TEST_ASSERT_TRUE(doc["zones"]["bounds"][zones.count].isNull());
    for (uint8_t i = 1; i < zones.count; ++i) {
        TEST_ASSERT_EQUAL_FLOAT(zones.bounds[i], doc["zones"]["bounds"][i].as<float>());
    }
    TEST_ASSERT_EQUAL_STRING("green", doc["zones"]["tones"][0].as<const char *>());
    TEST_ASSERT_EQUAL_STRING("red", doc["zones"]["tones"][3].as<const char *>());
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_parse_accepts_month_metric_and_period);
    RUN_TEST(test_parse_refuses_bad_arguments);
    RUN_TEST(test_parse_knows_outdoor_temperature_only_while_weather_is_on);
    RUN_TEST(test_failures_carry_the_device_messages);
    RUN_TEST(test_month_json_has_line_band_and_gaps);
    RUN_TEST(test_year_json_names_the_window_days);
    RUN_TEST(test_lifetime_json_has_no_window_days);
    RUN_TEST(test_parse_knows_derived_readings_only_while_their_switch_is_on);
    RUN_TEST(test_derived_month_json_carries_the_device_zones);
    return UNITY_END();
}
