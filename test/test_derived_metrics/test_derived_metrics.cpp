// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include <unity.h>

#include <cmath>

#include "config/AppData.h"
#include "core/AirQualityEngine.h"
#include "core/DerivedMetrics.h"
#include "core/MathUtils.h"

using DerivedMetrics::Id;
using DerivedMetrics::Status;

namespace {

ChartsHistory::Entry entryWith(std::initializer_list<std::pair<ChartsHistory::Metric, float>> values) {
    ChartsHistory::Entry e;
    e.start_epoch = 1767225600;
    e.kind = ChartsHistory::Summary;
    for (const auto &v : values) {
        e.values[v.first] = v.second;
        e.minimum[v.first] = v.second;
        e.maximum[v.first] = v.second;
        e.samples[v.first] = 30;
        e.valid_mask |= ChartsHistory::metricBit(v.first);
    }
    return e;
}

ChartsHistory::Entry climate(float temp_c, float rh) {
    return entryWith({{ChartsHistory::METRIC_TEMPERATURE, temp_c}, {ChartsHistory::METRIC_HUMIDITY, rh}});
}

}  // namespace

void setUp() {}
void tearDown() {}

// Dew point, Magnus formula with the Sonntag (1990) constants 17.62 and
// 243.12 C that MathUtils uses, as published by the UK National Physical
// Laboratory ("How do I convert between dew point and relative humidity?",
// https://www.npl.co.uk/resources/q-a/dew-point-and-relative-humidity).
// Worked values: 20 C / 50 % gives 9.3 C (sensorcatalog.com dew point
// calculator, same formula); 20 C / 60 % gives 12.0 C (worked example in
// https://bluegrays.com/en/blog/dew-point-calculation-arduino).
void test_dew_point_matches_published_values() {
    DerivedMetrics::Value v = DerivedMetrics::fromEntry(climate(20.0f, 50.0f), DerivedMetrics::DEW_POINT);
    TEST_ASSERT_EQUAL(static_cast<int>(Status::Ok), static_cast<int>(v.status));
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 9.3f, v.value);
    v = DerivedMetrics::fromEntry(climate(20.0f, 60.0f), DerivedMetrics::DEW_POINT);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 12.0f, v.value);
}

// Absolute humidity: the saturated vapour density of water at 20 C is
// 17.3 g/m3 (HyperPhysics, "Saturated vapor pressure and density",
// http://hyperphysics.phy-astr.gsu.edu/hbase/kinetic/watvap.html, table
// reproduced at https://www.physicsbootcamp.org/Water-Vapor-and-Humidity),
// so 50 % holds 8.65 g/m3.
void test_absolute_humidity_matches_published_values() {
    const DerivedMetrics::Value v =
        DerivedMetrics::fromEntry(climate(20.0f, 50.0f), DerivedMetrics::ABS_HUMIDITY);
    TEST_ASSERT_EQUAL(static_cast<int>(Status::Ok), static_cast<int>(v.status));
    TEST_ASSERT_FLOAT_WITHIN(0.1f, 8.65f, v.value);
}

// Mold risk is the author's own 0..10 heuristic (no published reference):
// the chart must show what the sensor page shows for the same averages.
void test_mold_risk_is_the_sensor_page_value() {
    const float cases[][2] = {{20.0f, 50.0f}, {25.0f, 80.0f}, {18.0f, 95.0f}, {30.0f, 100.0f}};
    for (const auto &c : cases) {
        const DerivedMetrics::Value v = DerivedMetrics::fromEntry(climate(c[0], c[1]), DerivedMetrics::MOLD_RISK);
        TEST_ASSERT_EQUAL(static_cast<int>(Status::Ok), static_cast<int>(v.status));
        TEST_ASSERT_EQUAL_FLOAT(static_cast<float>(MathUtils::compute_mold_risk_index(c[0], c[1])), v.value);
    }
    TEST_ASSERT_EQUAL_FLOAT(0.0f, DerivedMetrics::fromEntry(climate(20.0f, 50.0f), DerivedMetrics::MOLD_RISK).value);
    TEST_ASSERT_EQUAL_FLOAT(7.0f, DerivedMetrics::fromEntry(climate(25.0f, 80.0f), DerivedMetrics::MOLD_RISK).value);
}

// Missing or invalid inputs are a gap in the chart, never a zero.
void test_missing_or_refused_inputs_are_gaps() {
    const ChartsHistory::Entry gap;  // a Gap entry: nothing valid
    for (int d = 0; d < DerivedMetrics::kCount; ++d) {
        const DerivedMetrics::Value v = DerivedMetrics::fromEntry(gap, static_cast<Id>(d));
        TEST_ASSERT_EQUAL(static_cast<int>(Status::MissingInput), static_cast<int>(v.status));
        TEST_ASSERT_FALSE(v.ok());
    }
    // Temperature without humidity.
    ChartsHistory::Entry temp_only = entryWith({{ChartsHistory::METRIC_TEMPERATURE, 21.0f}});
    TEST_ASSERT_EQUAL(static_cast<int>(Status::MissingInput),
                      static_cast<int>(DerivedMetrics::fromEntry(temp_only, DerivedMetrics::DEW_POINT).status));
    // A value present but its valid bit clear is not used.
    ChartsHistory::Entry unflagged = climate(20.0f, 50.0f);
    unflagged.valid_mask &= static_cast<uint16_t>(~ChartsHistory::metricBit(ChartsHistory::METRIC_HUMIDITY));
    TEST_ASSERT_EQUAL(static_cast<int>(Status::MissingInput),
                      static_cast<int>(DerivedMetrics::fromEntry(unflagged, DerivedMetrics::ABS_HUMIDITY).status));
    // Non-finite means are refused as missing.
    TEST_ASSERT_EQUAL(static_cast<int>(Status::MissingInput),
                      static_cast<int>(DerivedMetrics::fromEntry(climate(NAN, 50.0f), DerivedMetrics::DEW_POINT).status));
    // Humidity 0 (the formula refuses it) and humidity over 100 for mold risk.
    TEST_ASSERT_EQUAL(static_cast<int>(Status::OutOfRange),
                      static_cast<int>(DerivedMetrics::fromEntry(climate(20.0f, 0.0f), DerivedMetrics::DEW_POINT).status));
    TEST_ASSERT_EQUAL(static_cast<int>(Status::OutOfRange),
                      static_cast<int>(DerivedMetrics::fromEntry(climate(20.0f, 101.0f), DerivedMetrics::MOLD_RISK).status));
    // Only temperature and humidity: the AQI has nothing to score.
    TEST_ASSERT_EQUAL(static_cast<int>(Status::MissingInput),
                      static_cast<int>(DerivedMetrics::fromEntry(climate(20.0f, 50.0f), DerivedMetrics::AQI).status));
    TEST_ASSERT_EQUAL(static_cast<int>(Status::BadId),
                      static_cast<int>(DerivedMetrics::fromEntry(climate(20.0f, 50.0f), DerivedMetrics::COUNT).status));
}

// The AQI of a five-minute entry is the author's engine on the same values.
void test_aqi_equals_the_engine_on_the_same_values() {
    const ChartsHistory::Entry e = entryWith({{ChartsHistory::METRIC_PM05, 310.0f},
                                              {ChartsHistory::METRIC_PM1, 6.0f},
                                              {ChartsHistory::METRIC_PM25, 18.4f},
                                              {ChartsHistory::METRIC_PM4, 20.0f},
                                              {ChartsHistory::METRIC_PM10, 24.0f},
                                              {ChartsHistory::METRIC_CO2, 1150.4f},
                                              {ChartsHistory::METRIC_VOC, 180.6f},
                                              {ChartsHistory::METRIC_NOX, 3.0f},
                                              {ChartsHistory::METRIC_HCHO, 40.0f},
                                              {ChartsHistory::METRIC_CO, 2.0f}});
    SensorData data;
    data.pm05 = 310.0f;
    data.pm05_valid = true;
    data.pm1 = 6.0f;
    data.pm1_valid = true;
    data.pm25 = 18.4f;
    data.pm25_valid = true;
    data.pm4 = 20.0f;
    data.pm4_valid = true;
    data.pm10 = 24.0f;
    data.pm10_valid = true;
    data.co2 = 1150;  // the means rounded to the whole numbers the engine takes
    data.co2_valid = true;
    data.voc_index = 181;
    data.voc_valid = true;
    data.nox_index = 3;
    data.nox_valid = true;
    data.hcho = 40.0f;
    data.hcho_valid = true;
    data.co_ppm = 2.0f;
    data.co_valid = true;
    data.co_sensor_present = true;
    const AirQualityEngine::Result expected = AirQualityEngine::evaluate(data, false);
    TEST_ASSERT_TRUE(expected.valid);
    const DerivedMetrics::Value v = DerivedMetrics::fromEntry(e, DerivedMetrics::AQI);
    TEST_ASSERT_EQUAL(static_cast<int>(Status::Ok), static_cast<int>(v.status));
    TEST_ASSERT_EQUAL_FLOAT(static_cast<float>(expected.score), v.value);

    // PM2.5 alone, as an entry without the other sensors.
    const ChartsHistory::Entry pm_only = entryWith({{ChartsHistory::METRIC_PM25, 55.0f}});
    SensorData pm;
    pm.pm25 = 55.0f;
    pm.pm25_valid = true;
    const AirQualityEngine::Result pm_expected = AirQualityEngine::evaluate(pm, false);
    TEST_ASSERT_TRUE(pm_expected.valid);
    TEST_ASSERT_EQUAL_FLOAT(static_cast<float>(pm_expected.score),
                            DerivedMetrics::fromEntry(pm_only, DerivedMetrics::AQI).value);
}

void test_ids_and_keys() {
    TEST_ASSERT_EQUAL(15, DerivedMetrics::metricId(DerivedMetrics::DEW_POINT));
    TEST_ASSERT_EQUAL(18, DerivedMetrics::metricId(DerivedMetrics::AQI));
    Id id = DerivedMetrics::DEW_POINT;
    TEST_ASSERT_TRUE(DerivedMetrics::idForMetric(17, id));
    TEST_ASSERT_EQUAL(static_cast<int>(DerivedMetrics::MOLD_RISK), static_cast<int>(id));
    TEST_ASSERT_FALSE(DerivedMetrics::idForMetric(14, id));
    TEST_ASSERT_FALSE(DerivedMetrics::idForMetric(19, id));
    TEST_ASSERT_EQUAL(static_cast<int>(DerivedMetrics::MOLD_RISK), static_cast<int>(id));
    TEST_ASSERT_EQUAL_STRING("dew_point", DerivedMetrics::key(DerivedMetrics::DEW_POINT));
    TEST_ASSERT_EQUAL_STRING("abs_humidity", DerivedMetrics::key(DerivedMetrics::ABS_HUMIDITY));
    TEST_ASSERT_EQUAL_STRING("mold_risk", DerivedMetrics::key(DerivedMetrics::MOLD_RISK));
    TEST_ASSERT_EQUAL_STRING("aqi", DerivedMetrics::key(DerivedMetrics::AQI));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_dew_point_matches_published_values);
    RUN_TEST(test_absolute_humidity_matches_published_values);
    RUN_TEST(test_mold_risk_is_the_sensor_page_value);
    RUN_TEST(test_missing_or_refused_inputs_are_gaps);
    RUN_TEST(test_aqi_equals_the_engine_on_the_same_values);
    RUN_TEST(test_ids_and_keys);
    return UNITY_END();
}
