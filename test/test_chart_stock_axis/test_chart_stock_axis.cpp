// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

// The stock chart scale (charts.axis_enabled off) is upstream's, unchanged.
// Every expected value below was printed by upstream main's own code (the
// inline formulas and compute_standard_graph_axis), run on the host with the
// same inputs.

#include <math.h>
#include <unity.h>

#include "ui/ChartStockAxis.h"

using ChartStockAxis::Range;

void setUp() {}
void tearDown() {}

namespace {

void assertRange(const Range &r, float lo, float hi, float step, int32_t y_min, int32_t y_max, uint8_t divisions) {
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, lo, r.y_min_display);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, hi, r.y_max_display);
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, step, r.step);
    TEST_ASSERT_EQUAL_INT32(y_min, r.y_min);
    TEST_ASSERT_EQUAL_INT32(y_max, r.y_max);
    TEST_ASSERT_EQUAL_UINT8(divisions, r.horizontal_divisions);
}

ChartStockAxis::Config wideConfig() {
    ChartStockAxis::Config c;
    c.fallback_center = 400.0f;
    c.min_span = 200.0f;
    c.fallback_half_span = 100.0f;
    c.fallback_step = 50.0f;
    c.last_resort_step = 10.0f;
    c.point_scale = 1.0f;
    c.min_coord_span = 10;
    return c;
}

} // namespace

void test_standard_pads_the_values_by_a_rounded_step() {
    assertRange(ChartStockAxis::standard(612.0f, 1043.0f, 900.0f, wideConfig()), 400.0f, 1400.0f, 200.0f, 400, 1400, 5);
}

void test_standard_flat_line_keeps_the_smallest_span() {
    assertRange(ChartStockAxis::standard(800.0f, 800.0f, 800.0f, wideConfig()), 750.0f, 850.0f, 50.0f, 750, 850, 3);
}

void test_standard_no_values_centres_on_the_fallback() {
    assertRange(ChartStockAxis::standard(NAN, NAN, NAN, wideConfig()), 300.0f, 500.0f, 50.0f, 300, 500, 4);
}

void test_standard_clamps_at_zero() {
    ChartStockAxis::Config c;
    c.fallback_center = 10.0f;
    c.min_span = 10.0f;
    c.fallback_half_span = 5.0f;
    c.fallback_step = 2.5f;
    c.last_resort_step = 1.0f;
    c.point_scale = 10.0f;
    c.min_coord_span = 10;
    c.clamp_min_zero = true;
    c.ensure_display_span_after_clamp = true;
    assertRange(ChartStockAxis::standard(0.4f, 3.2f, 1.0f, c), 0.0f, 10.0f, 5.0f, 0, 100, 3);
}

void test_temperature_celsius() {
    ChartStockAxis::TemperatureConfig c;
    c.min_span = 1.0f;
    c.fallback = 22.0f;
    c.units_c = true;
    assertRange(ChartStockAxis::temperature(21.3f, 23.9f, 22.0f, c), 20.0f, 25.0f, 1.0f, 200, 250, 5);
}

void test_temperature_fahrenheit_flat() {
    ChartStockAxis::TemperatureConfig c;
    c.min_span = 2.0f;
    c.fallback = 70.0f;
    c.units_c = false;
    assertRange(ChartStockAxis::temperature(70.0f, 70.0f, 70.0f, c), 69.5f, 70.5f, 0.5f, 695, 705, 3);
}

void test_humidity() {
    assertRange(ChartStockAxis::humidity(38.0f, 47.0f), 30.0f, 55.0f, 5.0f, 300, 550, 5);
}

void test_humidity_stops_at_100() {
    assertRange(ChartStockAxis::humidity(92.0f, 99.0f), 85.0f, 100.0f, 5.0f, 850, 1000, 3);
}

void test_pressure_hpa() {
    assertRange(ChartStockAxis::pressure(1008.2f, 1013.6f, 1010.0f, 1013.0f, false, 10.0f), 1006.0f, 1016.0f, 2.0f,
                10060, 10160, 5);
}

void test_pressure_inhg() {
    assertRange(ChartStockAxis::pressure(29.80f, 29.95f, 29.9f, 29.91f, true, 100.0f), 29.75f, 30.0f, 0.05f, 2974,
                3000, 5);
}

void test_pm05_low_readings_keep_the_stock_span() {
    // PM0.5 readings 1..4 #/cm3 (Dec 25, 2026): the stock chart keeps its
    // 200 minimum span, clamped at zero, so 0..50 in one 50 step.
    ChartStockAxis::Config c;
    c.fallback_center = 250.0f;
    c.min_span = 200.0f;
    c.fallback_half_span = 200.0f;
    c.fallback_step = 100.0f;
    c.point_scale = 1.0f;
    c.clamp_min_zero = true;
    assertRange(ChartStockAxis::standard(1.0f, 4.0f, 2.0f, c), 0.0f, 50.0f, 50.0f, 0, 50, 3);
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_standard_pads_the_values_by_a_rounded_step);
    RUN_TEST(test_standard_flat_line_keeps_the_smallest_span);
    RUN_TEST(test_standard_no_values_centres_on_the_fallback);
    RUN_TEST(test_standard_clamps_at_zero);
    RUN_TEST(test_temperature_celsius);
    RUN_TEST(test_temperature_fahrenheit_flat);
    RUN_TEST(test_humidity);
    RUN_TEST(test_humidity_stops_at_100);
    RUN_TEST(test_pressure_hpa);
    RUN_TEST(test_pressure_inhg);
    RUN_TEST(test_pm05_low_readings_keep_the_stock_span);
    return UNITY_END();
}
