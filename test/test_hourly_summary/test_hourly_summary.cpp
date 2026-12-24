// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include <unity.h>

#include <string>
#include <vector>

#include "ArduinoMock.h"
#include "SdTempRoot.h"
#include "core/Logger.h"
#include "core/WakePowerGuard.h"
#include "modules/HistoryBucket.h"
#include "modules/LongHistoryFiles.h"
#include "modules/QuarterHourLogger.h"
#include "modules/SdCardManager.h"

namespace {

constexpr uint32_t kNov1 = 1793491200;  // 2026-11-01T00:00:00Z
constexpr uint32_t kQ = QuarterHourRow::kQuarterSeconds;
constexpr int TEMP = ChartsHistory::METRIC_TEMPERATURE;

SdTempRoot *g_root = nullptr;

QuarterHourRow::Row quarter(uint32_t start, float value) {
    QuarterHourRow::Row r;
    r.start_epoch = start;
    HistoryAggregate &a = r.metrics[TEMP];
    a.count = 30;
    a.sum = 30.0 * value + 0.125;
    a.min = value - 1.0f;
    a.max = value + 1.0f;
    a.min_epoch = start + 17;
    a.max_epoch = start + 800;
    return r;
}

void assertSameRecord(const QuarterHourRow::SpanRow &a, const QuarterHourRow::SpanRow &b) {
    TEST_ASSERT_EQUAL_UINT32(a.start_epoch, b.start_epoch);
    TEST_ASSERT_EQUAL_UINT32(a.end_epoch, b.end_epoch);
    for (int m = 0; m < ChartsHistory::kMetricCount; ++m) {
        TEST_ASSERT_EQUAL_UINT32(a.metrics[m].count, b.metrics[m].count);
        TEST_ASSERT_TRUE(a.metrics[m].sum == b.metrics[m].sum);
        TEST_ASSERT_TRUE(a.metrics[m].min == b.metrics[m].min);
        TEST_ASSERT_TRUE(a.metrics[m].max == b.metrics[m].max);
        TEST_ASSERT_EQUAL_UINT32(a.metrics[m].min_epoch, b.metrics[m].min_epoch);
        TEST_ASSERT_EQUAL_UINT32(a.metrics[m].max_epoch, b.metrics[m].max_epoch);
    }
}

} // namespace

void setUp() {
    setMillis(0);
    WakePowerGuard::resetForTest();
    Logger::resetRecentForTest();
    g_root = new SdTempRoot();
}

void tearDown() {
    delete g_root;
    g_root = nullptr;
    WakePowerGuard::resetForTest();
}

void test_span_rows_round_trip_and_layouts_do_not_mix() {
    QuarterHourRow::SpanRow span;
    span.start_epoch = kNov1;
    span.end_epoch = kNov1 + 92 * kQ; // a 23-hour local day
    span.metrics[TEMP] = quarter(kNov1 + 80 * kQ, 21.5f).metrics[TEMP];
    String text;
    TEST_ASSERT_EQUAL(0, static_cast<int>(QuarterHourRow::appendSpanRow(span, text)));
    QuarterHourRow::SpanRow back;
    TEST_ASSERT_EQUAL(0, static_cast<int>(QuarterHourRow::decodeSpanRow(text.c_str(), text.length() - 1, back)));
    assertSameRecord(span, back);
    String qh, sh;
    QuarterHourRow::appendHeader(qh);
    QuarterHourRow::appendSpanHeader(sh);
    TEST_ASSERT_EQUAL(static_cast<int>(QuarterHourRow::DecodeResult::BadHeader),
                      static_cast<int>(QuarterHourRow::decodeHeader(sh.c_str(), sh.length() - 1)));
    TEST_ASSERT_EQUAL(static_cast<int>(QuarterHourRow::DecodeResult::BadHeader),
                      static_cast<int>(QuarterHourRow::decodeSpanHeader(qh.c_str(), qh.length() - 1)));
    QuarterHourRow::SpanRow reversed = span;
    reversed.end_epoch = span.start_epoch;
    String unchanged;
    TEST_ASSERT_EQUAL(static_cast<int>(QuarterHourRow::EncodeResult::BadStart),
                      static_cast<int>(QuarterHourRow::appendSpanRow(reversed, unchanged)));
    TEST_ASSERT_EQUAL_UINT32(0, unchanged.length());
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_span_rows_round_trip_and_layouts_do_not_mix);
    return UNITY_END();
}
