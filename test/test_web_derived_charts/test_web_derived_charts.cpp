// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

// The web charts of the derived readings (charts.derived_enabled;
// docs/CHARTS_HISTORY.md "Derived readings"):
// - switch off: every /api/charts answer is the author's, byte for byte
//   (golden.h, captured from the base branch), and "derived" is an unknown
//   group that answers as core, as before;
// - switch on: /api/charts?group=derived has the same frame as the other
//   groups, and each point is DerivedMetrics::fromEntry on the same entry,
//   a gap where it gives no value, with the device's zones.

#include <unity.h>

#include <ArduinoJson.h>

#include "core/DerivedMetrics.h"
#include "fixture.h"
#include "golden.h"
#include "modules/DisplayThresholds.h"
#include "ui/DerivedChart.h"
#include "web/WebChartsApiUtils.h"
#include "web/WebChartsUtils.h"
#include "web/WebDerivedCharts.h"

void setUp() {}
void tearDown() {}

namespace {

String chartsJson(const WebChartsApiUtils::HistoryView &h, const char *window, const char *group, bool stats,
                  bool outdoor) {
    ArduinoJson::JsonDocument doc;
    WebChartsApiUtils::fillJson(doc.to<ArduinoJson::JsonObject>(), h, window, group, "ppm", stats, outdoor);
    String json;
    serializeJson(doc, json);
    return json;
}

String derivedJson(const WebChartsApiUtils::HistoryView &h, const char *window) {
    ArduinoJson::JsonDocument doc;
    WebChartsApiUtils::fillDerivedJson(doc.to<ArduinoJson::JsonObject>(), h, window, DisplayThresholds::defaults());
    String json;
    serializeJson(doc, json);
    return json;
}

}  // namespace

void test_switch_off_charts_answers_are_the_authors() {
    const DerivedWebFixture::History h = DerivedWebFixture::history();
    for (const DerivedWebGolden::Case &c : DerivedWebGolden::kCases) {
        const String json = chartsJson(h, c.window, c.group, c.stats, c.outdoor);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(c.json, json.c_str(), c.group);
    }
}

void test_switch_off_history_answer_is_the_authors() {
    const DerivedWebFixture::History h = DerivedWebFixture::history();
    ArduinoJson::JsonDocument doc;
    WebChartsApiUtils::fillHistoryJson(doc.to<ArduinoJson::JsonObject>(), h, 0, 8);
    String json;
    serializeJson(doc, json);
    TEST_ASSERT_EQUAL_STRING(DerivedWebGolden::kHistory, json.c_str());
}

// The handler sends group=derived to fillDerivedJson only while the switch is
// on and the group names it; off it goes to fillJson, which answers as core.
void test_derived_group_is_named_only_by_derived() {
    TEST_ASSERT_TRUE(WebChartsUtils::chartGroupIsDerived("derived"));
    TEST_ASSERT_TRUE(WebChartsUtils::chartGroupIsDerived(" Derived "));
    TEST_ASSERT_FALSE(WebChartsUtils::chartGroupIsDerived("core"));
    TEST_ASSERT_FALSE(WebChartsUtils::chartGroupIsDerived("pm"));
    TEST_ASSERT_FALSE(WebChartsUtils::chartGroupIsDerived(""));
    TEST_ASSERT_FALSE(WebChartsUtils::chartGroupIsDerived("derivedx"));
    const DerivedWebFixture::History h = DerivedWebFixture::history();
    TEST_ASSERT_EQUAL_STRING(chartsJson(h, "1h", "core", false, false).c_str(),
                             chartsJson(h, "1h", "derived", false, false).c_str());
}

void test_switch_on_frame_matches_the_other_groups() {
    const DerivedWebFixture::History h = DerivedWebFixture::history();
    const char *windows[] = {"1h", "3h", "24h"};
    for (const char *window : windows) {
        ArduinoJson::JsonDocument core;
        ArduinoJson::JsonDocument derived;
        TEST_ASSERT_FALSE(deserializeJson(core, chartsJson(h, window, "core", false, false)));
        TEST_ASSERT_FALSE(deserializeJson(derived, derivedJson(h, window)));
        TEST_ASSERT_EQUAL_STRING("derived", derived["group"].as<const char *>());
        const char *same[] = {"schema_version", "value_semantics", "success", "window", "step_s", "points",
                              "available", "record_kind", "timestamps"};
        for (const char *field : same) {
            String a;
            String b;
            serializeJson(core[field], a);
            serializeJson(derived[field], b);
            TEST_ASSERT_EQUAL_STRING_MESSAGE(a.c_str(), b.c_str(), field);
        }
    }
}

void test_switch_on_points_are_derived_metrics_of_the_same_entries() {
    const DerivedWebFixture::History h = DerivedWebFixture::history();
    ArduinoJson::JsonDocument doc;
    TEST_ASSERT_FALSE(deserializeJson(doc, derivedJson(h, "1h")));
    const uint16_t points = doc["points"].as<uint16_t>();
    TEST_ASSERT_EQUAL_UINT16(12, points);
    const uint16_t prefix = static_cast<uint16_t>(points - h.entries.size());
    ArduinoJson::JsonArray series = doc["series"].as<ArduinoJson::JsonArray>();
    TEST_ASSERT_EQUAL_UINT(DerivedMetrics::kCount, series.size());
    const char *units[] = {"C", "g/m3", "idx", "idx"};
    for (size_t s = 0; s < series.size(); ++s) {
        const WebDerivedCharts::Spec *spec = nullptr;
        TEST_ASSERT_TRUE(WebDerivedCharts::specAt(s, spec));
        ArduinoJson::JsonObject item = series[s];
        TEST_ASSERT_EQUAL_STRING(DerivedMetrics::key(spec->id), item["key"].as<const char *>());
        TEST_ASSERT_EQUAL_STRING(units[s], item["unit"].as<const char *>());
        // No range, so no band: no statistics arrays.
        TEST_ASSERT_TRUE(item["min"].isNull());
        TEST_ASSERT_TRUE(item["max"].isNull());
        ArduinoJson::JsonArray values = item["values"];
        TEST_ASSERT_EQUAL_UINT(points, values.size());
        bool have_latest = false;
        float latest = 0.0f;
        for (uint16_t slot = 0; slot < points; ++slot) {
            if (slot < prefix) {
                TEST_ASSERT_TRUE(values[slot].isNull());
                continue;
            }
            const DerivedMetrics::Value expected = DerivedMetrics::fromEntry(h.entries[slot - prefix], spec->id);
            if (expected.ok()) {
                TEST_ASSERT_FALSE(values[slot].isNull());
                TEST_ASSERT_EQUAL_FLOAT(expected.value, values[slot].as<float>());
                have_latest = true;
                latest = expected.value;
            } else {
                // A gap, never zero.
                TEST_ASSERT_TRUE(values[slot].isNull());
            }
        }
        if (have_latest) {
            TEST_ASSERT_EQUAL_FLOAT(latest, item["latest"].as<float>());
        } else {
            TEST_ASSERT_TRUE(item["latest"].isNull());
        }
        // The device's zones, open at both ends.
        DerivedChart::Zones zones;
        TEST_ASSERT_TRUE(DerivedChart::zones(spec->id, DisplayThresholds::defaults(), true, zones));
        ArduinoJson::JsonArray bounds = item["zones"]["bounds"];
        ArduinoJson::JsonArray tones = item["zones"]["tones"];
        TEST_ASSERT_EQUAL_UINT(zones.count + 1U, bounds.size());
        TEST_ASSERT_EQUAL_UINT(zones.count, tones.size());
        TEST_ASSERT_TRUE(bounds[0].isNull());
        TEST_ASSERT_TRUE(bounds[zones.count].isNull());
        for (uint8_t i = 1; i < zones.count; ++i) {
            TEST_ASSERT_EQUAL_FLOAT(zones.bounds[i], bounds[i].as<float>());
        }
    }
}

// The fixture's gap entry, the entry without humidity and the humidity-0
// entry give no dew point; the full summary does.
void test_switch_on_gaps_stay_gaps() {
    const DerivedWebFixture::History h = DerivedWebFixture::history();
    ArduinoJson::JsonDocument doc;
    TEST_ASSERT_FALSE(deserializeJson(doc, derivedJson(h, "1h")));
    TEST_ASSERT_EQUAL_STRING("dew_point", doc["series"][0]["key"].as<const char *>());
    ArduinoJson::JsonArray dew = doc["series"][0]["values"];
    TEST_ASSERT_FALSE(dew[7].isNull()); // full summary
    TEST_ASSERT_TRUE(dew[8].isNull());  // gap entry
    TEST_ASSERT_TRUE(dew[9].isNull());  // no humidity
    TEST_ASSERT_TRUE(dew[11].isNull()); // humidity 0
    TEST_ASSERT_EQUAL_FLOAT(DerivedMetrics::fromEntry(h.entries[0], DerivedMetrics::DEW_POINT).value,
                            dew[7].as<float>());
}

void test_zone_tones_are_the_devices() {
    ArduinoJson::JsonDocument doc;
    ArduinoJson::JsonObject root = doc.to<ArduinoJson::JsonObject>();
    TEST_ASSERT_TRUE(WebDerivedCharts::fillZonesJson(root, DerivedMetrics::AQI, DisplayThresholds::defaults()));
    String json;
    serializeJson(doc, json);
    TEST_ASSERT_EQUAL_STRING("{\"zones\":{\"bounds\":[null,50,75,null],\"tones\":[\"green\",\"yellow\",\"red\"]}}",
                             json.c_str());
    ArduinoJson::JsonDocument bad;
    TEST_ASSERT_FALSE(WebDerivedCharts::fillZonesJson(bad.to<ArduinoJson::JsonObject>(),
                                                      static_cast<DerivedMetrics::Id>(DerivedMetrics::kCount),
                                                      DisplayThresholds::defaults()));
    TEST_ASSERT_TRUE(bad["zones"].isNull());
}

void test_specs_know_the_four_keys_only() {
    const char *keys[] = {"dew_point", "abs_humidity", "mold_risk", "aqi"};
    for (size_t i = 0; i < 4; ++i) {
        const WebDerivedCharts::Spec *spec = nullptr;
        TEST_ASSERT_TRUE(WebDerivedCharts::specForKey(keys[i], spec));
        TEST_ASSERT_EQUAL_STRING(keys[i], DerivedMetrics::key(spec->id));
    }
    const WebDerivedCharts::Spec *spec = nullptr;
    TEST_ASSERT_FALSE(WebDerivedCharts::specForKey("co2", spec));
    TEST_ASSERT_FALSE(WebDerivedCharts::specAt(4, spec));
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_switch_off_charts_answers_are_the_authors);
    RUN_TEST(test_switch_off_history_answer_is_the_authors);
    RUN_TEST(test_derived_group_is_named_only_by_derived);
    RUN_TEST(test_switch_on_frame_matches_the_other_groups);
    RUN_TEST(test_switch_on_points_are_derived_metrics_of_the_same_entries);
    RUN_TEST(test_switch_on_gaps_stay_gaps);
    RUN_TEST(test_zone_tones_are_the_devices);
    RUN_TEST(test_specs_know_the_four_keys_only);
    return UNITY_END();
}
