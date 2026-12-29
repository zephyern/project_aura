// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include <math.h>
#include <stdio.h>
#include <unity.h>

#include "modules/ChartsHistory.h"
#include "ui/MultiChartPalette.h"

// Every two lines of the multi-sensor chart can be on it together, so every
// pair of colours must be clearly apart (src/ui/MultiChartPalette.h).

namespace {

struct Lab {
    double l, a, b;
};

double linear(double c) {
    return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4);
}

double labF(double t) {
    return t > 216.0 / 24389.0 ? cbrt(t) : (24389.0 / 27.0 * t + 16.0) / 116.0;
}

// sRGB to CIELAB, D65 white.
Lab toLab(uint32_t rgb) {
    const double r = linear(((rgb >> 16) & 0xFF) / 255.0);
    const double g = linear(((rgb >> 8) & 0xFF) / 255.0);
    const double b = linear((rgb & 0xFF) / 255.0);
    const double x = (0.4124564 * r + 0.3575761 * g + 0.1804375 * b) / 0.95047;
    const double y = 0.2126729 * r + 0.7151522 * g + 0.0721750 * b;
    const double z = (0.0193339 * r + 0.1191920 * g + 0.9503041 * b) / 1.08883;
    const double fx = labF(x), fy = labF(y), fz = labF(z);
    return {116.0 * fy - 16.0, 500.0 * (fx - fy), 200.0 * (fy - fz)};
}

double rad(double deg) {
    return deg * M_PI / 180.0;
}

double hueDeg(double b, double a) {
    if (a == 0 && b == 0) return 0;
    const double h = atan2(b, a) * 180.0 / M_PI;
    return h < 0 ? h + 360.0 : h;
}

// CIEDE2000 (Sharma, Wu and Dalal, 2005), kL = kC = kH = 1.
double deltaE2000(const Lab &c1, const Lab &c2) {
    const double C1 = hypot(c1.a, c1.b), C2 = hypot(c2.a, c2.b);
    const double Cb7 = pow((C1 + C2) / 2.0, 7);
    const double G = 0.5 * (1.0 - sqrt(Cb7 / (Cb7 + pow(25.0, 7))));
    const double a1 = (1.0 + G) * c1.a, a2 = (1.0 + G) * c2.a;
    const double C1p = hypot(a1, c1.b), C2p = hypot(a2, c2.b);
    const double h1 = hueDeg(c1.b, a1), h2 = hueDeg(c2.b, a2);
    const double dL = c2.l - c1.l, dC = C2p - C1p;
    double dh = 0;
    if (C1p * C2p != 0) {
        dh = h2 - h1;
        if (dh > 180) dh -= 360;
        else if (dh < -180) dh += 360;
    }
    const double dH = 2.0 * sqrt(C1p * C2p) * sin(rad(dh / 2.0));
    const double Lb = (c1.l + c2.l) / 2.0, Cbp = (C1p + C2p) / 2.0;
    double hb = h1 + h2;
    if (C1p * C2p != 0) {
        if (fabs(h1 - h2) <= 180) hb = (h1 + h2) / 2.0;
        else hb = h1 + h2 < 360 ? (h1 + h2 + 360) / 2.0 : (h1 + h2 - 360) / 2.0;
    }
    const double T = 1 - 0.17 * cos(rad(hb - 30)) + 0.24 * cos(rad(2 * hb)) + 0.32 * cos(rad(3 * hb + 6)) -
                     0.20 * cos(rad(4 * hb - 63));
    const double dTheta = 30.0 * exp(-pow((hb - 275.0) / 25.0, 2));
    const double Cbp7 = pow(Cbp, 7);
    const double Rc = 2.0 * sqrt(Cbp7 / (Cbp7 + pow(25.0, 7)));
    const double Sl = 1 + 0.015 * pow(Lb - 50, 2) / sqrt(20 + pow(Lb - 50, 2));
    const double Sc = 1 + 0.045 * Cbp;
    const double Sh = 1 + 0.015 * Cbp * T;
    const double Rt = -sin(rad(2 * dTheta)) * Rc;
    return sqrt(pow(dL / Sl, 2) + pow(dC / Sc, 2) + pow(dH / Sh, 2) + Rt * (dC / Sc) * (dH / Sh));
}

const char *const kNames[] = {"CO2",   "temperature", "humidity", "pressure", "CO",   "VOC",
                              "NOx",   "HCHO",        "PM0.5",    "PM1",      "PM2.5", "PM4",
                              "PM10",  "optional gas", "outdoor temperature"};

} // namespace

void setUp() {}
void tearDown() {}

// The formula against pairs from Sharma et al.'s published test data.
void test_delta_e_matches_the_published_pairs() {
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 2.0425f, static_cast<float>(deltaE2000({50.0, 2.6772, -79.7751}, {50.0, 0.0, -82.7485})));
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 1.0000f, static_cast<float>(deltaE2000({50.0, 2.5, 0.0}, {50.0, 3.1736, 0.5854})));
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 19.4535f, static_cast<float>(deltaE2000({50.0, 2.5, 0.0}, {58.0, 24.0, 15.0})));
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 7.1792f, static_cast<float>(deltaE2000({50.0, 2.49, -0.001}, {50.0, -2.49, 0.0009})));
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 1.2644f, static_cast<float>(deltaE2000({60.2574, -34.0099, 36.2677}, {60.4626, -34.1751, 39.4387})));
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.9082f, static_cast<float>(deltaE2000({2.0776, 0.0795, -1.1350}, {0.9033, -0.0636, -0.5514})));
}

void test_one_colour_per_metric() {
    TEST_ASSERT_EQUAL(ChartsHistory::kMetricCount, MultiChartPalette::kCount);
    TEST_ASSERT_EQUAL(MultiChartPalette::kCount, sizeof(kNames) / sizeof(kNames[0]));
    TEST_ASSERT_EQUAL_HEX32(MultiChartPalette::kOutdoorTemperature,
                            MultiChartPalette::kColours[ChartsHistory::METRIC_OUTDOOR_TEMP]);
}

// The case that started this: the old CO2 blue next to the outdoor cyan.
void test_the_old_co2_blue_would_fail() {
    const double d = deltaE2000(toLab(0x4FC3F7), toLab(MultiChartPalette::kOutdoorTemperature));
    TEST_ASSERT_TRUE(d < MultiChartPalette::kMinDistance);
}

void test_every_pair_is_clearly_apart() {
    double closest = 1e9;
    size_t ci = 0, cj = 0;
    for (size_t i = 0; i < MultiChartPalette::kCount; ++i) {
        for (size_t j = i + 1; j < MultiChartPalette::kCount; ++j) {
            const double d = deltaE2000(toLab(MultiChartPalette::kColours[i]), toLab(MultiChartPalette::kColours[j]));
            if (d < closest) {
                closest = d;
                ci = i;
                cj = j;
            }
            if (d < MultiChartPalette::kMinDistance) {
                char msg[128];
                snprintf(msg, sizeof(msg), "%s #%06X and %s #%06X are only %.1f apart", kNames[i],
                         static_cast<unsigned>(MultiChartPalette::kColours[i]), kNames[j],
                         static_cast<unsigned>(MultiChartPalette::kColours[j]), d);
                TEST_FAIL_MESSAGE(msg);
            }
        }
    }
    printf("closest pair: %s and %s, %.1f apart\n", kNames[ci], kNames[cj], closest);
}

// Lines often shown together: one unit (the PM lines; CO2, CO and the optional
// gas in ppm; VOC and NOx), and temperature, outdoor and CO2 (the chart's
// usual pick).
void test_lines_shown_together_are_further_apart() {
    const ChartsHistory::Metric groups[][4] = {
        {ChartsHistory::METRIC_TEMPERATURE, ChartsHistory::METRIC_OUTDOOR_TEMP, ChartsHistory::METRIC_CO2, ChartsHistory::METRIC_COUNT},
        {ChartsHistory::METRIC_PM1, ChartsHistory::METRIC_PM25, ChartsHistory::METRIC_PM4, ChartsHistory::METRIC_PM10},
        {ChartsHistory::METRIC_CO2, ChartsHistory::METRIC_CO, ChartsHistory::METRIC_OPTIONAL_GAS, ChartsHistory::METRIC_COUNT},
        {ChartsHistory::METRIC_VOC, ChartsHistory::METRIC_NOX, ChartsHistory::METRIC_COUNT, ChartsHistory::METRIC_COUNT},
        {ChartsHistory::METRIC_TEMPERATURE, ChartsHistory::METRIC_HUMIDITY, ChartsHistory::METRIC_COUNT, ChartsHistory::METRIC_COUNT},
    };
    for (const auto &group : groups) {
        for (size_t i = 0; i < 4 && group[i] != ChartsHistory::METRIC_COUNT; ++i) {
            for (size_t j = i + 1; j < 4 && group[j] != ChartsHistory::METRIC_COUNT; ++j) {
                const uint32_t a = MultiChartPalette::kColours[group[i]], b = MultiChartPalette::kColours[group[j]];
                const double d = deltaE2000(toLab(a), toLab(b));
                if (d < MultiChartPalette::kMinDistanceTogether) {
                    char msg[128];
                    snprintf(msg, sizeof(msg), "%s and %s are shown together but only %.1f apart", kNames[group[i]],
                             kNames[group[j]], d);
                    TEST_FAIL_MESSAGE(msg);
                }
            }
        }
    }
}

void test_every_colour_shows_on_the_dark_chart() {
    for (size_t i = 0; i < MultiChartPalette::kCount; ++i) {
        const double l = toLab(MultiChartPalette::kColours[i]).l;
        if (l < MultiChartPalette::kMinLightness) {
            char msg[96];
            snprintf(msg, sizeof(msg), "%s #%06X is too dark (L* %.1f)", kNames[i],
                     static_cast<unsigned>(MultiChartPalette::kColours[i]), l);
            TEST_FAIL_MESSAGE(msg);
        }
    }
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_delta_e_matches_the_published_pairs);
    RUN_TEST(test_one_colour_per_metric);
    RUN_TEST(test_the_old_co2_blue_would_fail);
    RUN_TEST(test_every_pair_is_clearly_apart);
    RUN_TEST(test_lines_shown_together_are_further_apart);
    RUN_TEST(test_every_colour_shows_on_the_dark_chart);
    return UNITY_END();
}
