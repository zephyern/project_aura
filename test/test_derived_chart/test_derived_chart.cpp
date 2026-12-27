// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

// The device charts of the derived readings (ui/DerivedChart.h): switch off
// means no chart, each 1h/3h/24h point is worked out at draw time from a
// ChartsHistory entry with gaps for missing inputs, and the zones come from
// the author's thresholds.

#include <unity.h>

#include "core/AirQualityEngine.h"
#include "core/MathUtils.h"
#include "ui/DerivedChart.h"

namespace {

ChartsHistory::Entry entryWith(std::initializer_list<std::pair<ChartsHistory::Metric, float>> values) {
    ChartsHistory::Entry e;
    e.start_epoch = 1767225600;
    e.kind = ChartsHistory::Summary;
    for (const auto &v : values) {
        e.values[v.first] = v.second;
        e.minimum[v.first] = v.second - 1.0f;
        e.maximum[v.first] = v.second + 1.0f;
        e.samples[v.first] = 30;
        e.valid_mask |= ChartsHistory::metricBit(v.first);
    }
    return e;
}

DisplayThresholds::Config defaults() {
    return DisplayThresholds::defaults();
}

}  // namespace

void setUp() {}
void tearDown() {}

void test_switch_off_means_no_chart() {
    TEST_ASSERT_FALSE(DerivedChart::hasChart(false));
    TEST_ASSERT_TRUE(DerivedChart::hasChart(true));
}

void test_sample_is_the_formula_on_the_entry_means() {
    const ChartsHistory::Entry e =
        entryWith({{ChartsHistory::METRIC_TEMPERATURE, 21.0f}, {ChartsHistory::METRIC_HUMIDITY, 55.0f}});
    const ChartPlot::Sample dp = DerivedChart::sample(e, DerivedMetrics::DEW_POINT);
    TEST_ASSERT_TRUE(dp.valid);
    TEST_ASSERT_FALSE(dp.has_range);  // from the means: no min/max band
    TEST_ASSERT_EQUAL_FLOAT(MathUtils::compute_dew_point_c(21.0f, 55.0f), dp.mean);
    const ChartPlot::Sample ah = DerivedChart::sample(e, DerivedMetrics::ABS_HUMIDITY);
    TEST_ASSERT_TRUE(ah.valid);
    TEST_ASSERT_EQUAL_FLOAT(MathUtils::compute_absolute_humidity_gm3(21.0f, 55.0f), ah.mean);
    const ChartPlot::Sample mr = DerivedChart::sample(e, DerivedMetrics::MOLD_RISK);
    TEST_ASSERT_TRUE(mr.valid);
    TEST_ASSERT_EQUAL_FLOAT(static_cast<float>(MathUtils::compute_mold_risk_index(21.0f, 55.0f)), mr.mean);
}

void test_missing_input_is_a_gap_not_zero() {
    const ChartsHistory::Entry only_temp = entryWith({{ChartsHistory::METRIC_TEMPERATURE, 21.0f}});
    for (int id = 0; id < DerivedMetrics::kCount; ++id) {
        const ChartPlot::Sample s = DerivedChart::sample(only_temp, static_cast<DerivedMetrics::Id>(id));
        TEST_ASSERT_FALSE(s.valid);
    }
    const ChartsHistory::Entry empty;
    TEST_ASSERT_FALSE(DerivedChart::sample(empty, DerivedMetrics::AQI).valid);
    TEST_ASSERT_FALSE(DerivedChart::sample(empty, DerivedMetrics::COUNT).valid);
}

void test_aqi_sample_matches_the_engine() {
    const ChartsHistory::Entry e = entryWith({{ChartsHistory::METRIC_PM25, 30.0f},
                                              {ChartsHistory::METRIC_CO2, 1200.0f},
                                              {ChartsHistory::METRIC_VOC, 150.0f}});
    SensorData data;
    data.pm25 = 30.0f;
    data.pm25_valid = true;
    data.co2 = 1200;
    data.co2_valid = true;
    data.voc_index = 150;
    data.voc_valid = true;
    const AirQualityEngine::Result expected = AirQualityEngine::evaluate(data, false);
    TEST_ASSERT_TRUE(expected.valid);
    const ChartPlot::Sample s = DerivedChart::sample(e, DerivedMetrics::AQI);
    TEST_ASSERT_TRUE(s.valid);
    TEST_ASSERT_EQUAL_FLOAT(static_cast<float>(expected.score), s.mean);
}

void test_dew_point_zones_follow_the_thresholds_and_units() {
    const DisplayThresholds::Config cfg = defaults();
    DerivedChart::Zones z;
    TEST_ASSERT_TRUE(DerivedChart::zones(DerivedMetrics::DEW_POINT, cfg, true, z));
    TEST_ASSERT_EQUAL_UINT8(7, z.count);
    TEST_ASSERT_EQUAL_FLOAT(cfg.dew_point.orange_min, z.bounds[1]);
    TEST_ASSERT_EQUAL_FLOAT(cfg.dew_point.good_min, z.bounds[3]);
    TEST_ASSERT_EQUAL_FLOAT(cfg.dew_point.good_max, z.bounds[4]);
    TEST_ASSERT_EQUAL_FLOAT(cfg.dew_point.orange_max, z.bounds[6]);
    TEST_ASSERT_EQUAL(static_cast<int>(DerivedChart::Tone::Green), static_cast<int>(z.tones[3]));
    TEST_ASSERT_EQUAL(static_cast<int>(DerivedChart::Tone::Red), static_cast<int>(z.tones[0]));
    TEST_ASSERT_TRUE(DerivedChart::zones(DerivedMetrics::DEW_POINT, cfg, false, z));
    TEST_ASSERT_EQUAL_FLOAT(cfg.dew_point.good_min * 9.0f / 5.0f + 32.0f, z.bounds[3]);
    TEST_ASSERT_EQUAL_FLOAT(-1000.0f, z.bounds[0]);  // open ends stay open
    TEST_ASSERT_EQUAL_FLOAT(1000.0f, z.bounds[7]);
}

void test_absolute_humidity_zones_follow_the_thresholds() {
    const DisplayThresholds::Config cfg = defaults();
    DerivedChart::Zones z;
    TEST_ASSERT_TRUE(DerivedChart::zones(DerivedMetrics::ABS_HUMIDITY, cfg, false, z));
    TEST_ASSERT_EQUAL_UINT8(7, z.count);
    TEST_ASSERT_EQUAL_FLOAT(cfg.ah.good_min, z.bounds[3]);  // never converted
    TEST_ASSERT_EQUAL_FLOAT(cfg.ah.yellow_max, z.bounds[5]);
}

void test_mold_risk_and_aqi_zones_match_the_page_dot() {
    const DisplayThresholds::Config cfg = defaults();
    DerivedChart::Zones z;
    TEST_ASSERT_TRUE(DerivedChart::zones(DerivedMetrics::MOLD_RISK, cfg, true, z));
    TEST_ASSERT_EQUAL_UINT8(4, z.count);
    TEST_ASSERT_EQUAL_FLOAT(2.5f, z.bounds[1]);  // 0-2 green
    TEST_ASSERT_EQUAL_FLOAT(4.5f, z.bounds[2]);  // 3-4 yellow
    TEST_ASSERT_EQUAL_FLOAT(7.5f, z.bounds[3]);  // 5-7 orange, 8-10 red
    TEST_ASSERT_EQUAL(static_cast<int>(DerivedChart::Tone::Red), static_cast<int>(z.tones[3]));
    TEST_ASSERT_TRUE(DerivedChart::zones(DerivedMetrics::AQI, cfg, true, z));
    TEST_ASSERT_EQUAL_UINT8(3, z.count);
    TEST_ASSERT_EQUAL_FLOAT(50.0f, z.bounds[1]);
    TEST_ASSERT_EQUAL_FLOAT(75.0f, z.bounds[2]);
    TEST_ASSERT_EQUAL(static_cast<int>(AirQualityEngine::Band::Good),
                      static_cast<int>(AirQualityEngine::bandFromScore(50)));
    TEST_ASSERT_EQUAL(static_cast<int>(AirQualityEngine::Band::Moderate),
                      static_cast<int>(AirQualityEngine::bandFromScore(75)));
    TEST_ASSERT_FALSE(DerivedChart::zones(DerivedMetrics::COUNT, cfg, true, z));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_switch_off_means_no_chart);
    RUN_TEST(test_sample_is_the_formula_on_the_entry_means);
    RUN_TEST(test_missing_input_is_a_gap_not_zero);
    RUN_TEST(test_aqi_sample_matches_the_engine);
    RUN_TEST(test_dew_point_zones_follow_the_thresholds_and_units);
    RUN_TEST(test_absolute_humidity_zones_follow_the_thresholds);
    RUN_TEST(test_mold_risk_and_aqi_zones_match_the_page_dot);
    return UNITY_END();
}
