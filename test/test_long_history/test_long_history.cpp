// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include <unity.h>

#include <stdlib.h>
#include <time.h>

#include <algorithm>
#include <string>
#include <vector>

#include "ArduinoMock.h"
#include "SdTempRoot.h"
#include "core/Logger.h"
#include "core/WakePowerGuard.h"
#include "core/LocalDate.h"
#include "modules/ChartsHistory.h"
#include "modules/DailyExtremaHistory.h"
#include "modules/LongHistory.h"
#include "modules/LongHistoryFiles.h"
#include "modules/SdCardManager.h"

namespace {

constexpr uint32_t kNov8 = 1794096000;  // 2026-11-08T00:00:00Z
constexpr uint32_t kNov9 = 1794182400;  // 2026-11-09T00:00:00Z
constexpr uint32_t kNov10 = 1794268800; // 2026-11-10T00:00:00Z
constexpr uint32_t kQ = QuarterHourRow::kQuarterSeconds;
constexpr uint32_t kH = 3600;
constexpr const char *kNewYork = "EST5EDT,M3.2.0,M11.1.0";
constexpr const char *kDays = "/aura/history/days/2026.csv";
constexpr const char *kHeader = "date,metric,unit,min,min_time,max,max_time,sample_count\n";
constexpr int TEMP = ChartsHistory::METRIC_TEMPERATURE;
constexpr int PRESSURE = ChartsHistory::METRIC_PRESSURE;

SdTempRoot *g_root = nullptr;

QuarterHourRow::Row quarter(uint32_t start) {
    QuarterHourRow::Row r;
    r.start_epoch = start;
    HistoryAggregate &a = r.metrics[TEMP];
    a.count = 3;
    a.sum = 60.0;
    a.min = 20.0f;
    a.max = 20.0f;
    a.min_epoch = start;
    a.max_epoch = start;
    return r;
}

// 15-minute files with a row every quarter in [from, to).
void writeQuarters(uint32_t from, uint32_t to) {
    for (uint32_t day = from - from % 86400; day < to; day += 86400) {
        String text;
        QuarterHourRow::appendHeader(text);
        for (uint32_t t = std::max(day, from); t < std::min(day + 86400, to); t += kQ) {
            TEST_ASSERT_EQUAL(0, static_cast<int>(QuarterHourRow::appendRow(quarter(t), text)));
        }
        uint32_t key = 0;
        char path[LongHistoryFiles::kPathCapacity];
        TEST_ASSERT_TRUE(LocalDate::utcDayKey(static_cast<time_t>(day), key));
        TEST_ASSERT_TRUE(LongHistoryFiles::quarterFilePath(key, path));
        g_root->write(path, text.c_str());
    }
}

bool collectText(const char *text, size_t len, void *context) {
    static_cast<std::string *>(context)->append(text, len);
    return true;
}

struct Rig {
    SdCardManager sd;
    ChartsHistory charts;
    LongHistory history{sd};
    Rig() {
        g_root->mount(sd);
        TEST_ASSERT_TRUE(history.attach(charts));
        history.setEnabled(true);
    }
};

} // namespace

void setUp() {
    setMillis(0);
    WakePowerGuard::resetForTest();
    Logger::resetRecentForTest();
    setenv("TZ", kNewYork, 1);
    tzset();
    g_root = new SdTempRoot();
}

void tearDown() {
    delete g_root;
    g_root = nullptr;
    WakePowerGuard::resetForTest();
}

void test_daily_csv_uses_the_upstream_format() {
    // One local day (Nov 9 in New York: 05:00Z to 05:00Z next day).
    QuarterHourRow::SpanRow day;
    day.start_epoch = kNov9 + 5 * kH;
    day.end_epoch = kNov10 + 5 * kH;
    HistoryAggregate &t = day.metrics[TEMP];
    t.count = 288;
    t.sum = 288.0 * 20.0;
    t.min = 19.5f;
    t.max = 21.5f;
    t.min_epoch = kNov9 + 11 * kH + 7;  // 06:00:07 local
    t.max_epoch = kNov9 + 20 * kH + 30; // 15:00:30 local
    HistoryAggregate &p = day.metrics[PRESSURE];
    p.count = 10;
    p.sum = 10132.0;
    p.min = 1013.2f;
    p.max = 1020.0f;
    p.min_epoch = kNov9 + 6 * kH;
    p.max_epoch = kNov9 + 7 * kH;
    String text;
    QuarterHourRow::appendSpanHeader(text);
    TEST_ASSERT_EQUAL(0, static_cast<int>(QuarterHourRow::appendSpanRow(day, text)));
    g_root->write(kDays, text.c_str());

    Rig rig;
    std::string c, f;
    size_t bytes = 0;
    uint32_t last_end = 0;
    TEST_ASSERT_EQUAL(0, static_cast<int>(rig.history.dailyCsv(true, UINT32_MAX, &collectText, &c, bytes, last_end)));
    TEST_ASSERT_EQUAL_STRING((std::string(kHeader) +
                              "2026-11-09,temperature,C,19.5,06:00:07,21.5,15:00:30,288\n"
                              "2026-11-09,pressure,hPa,1013.2,01:00:00,1020.0,02:00:00,10\n")
                                 .c_str(),
                             c.c_str());
    TEST_ASSERT_EQUAL_UINT32(c.size(), bytes);
    TEST_ASSERT_EQUAL_UINT32(day.end_epoch, last_end);
    TEST_ASSERT_EQUAL_STRING(kHeader, DailyExtremaHistory::csvHeader());
    TEST_ASSERT_EQUAL(0, static_cast<int>(rig.history.dailyCsv(false, UINT32_MAX, &collectText, &f, bytes, last_end)));
    TEST_ASSERT_EQUAL_STRING((std::string(kHeader) +
                              "2026-11-09,temperature,F,67.1,06:00:07,70.7,15:00:30,288\n"
                              "2026-11-09,pressure,inHg,29.92,01:00:00,30.12,02:00:00,10\n")
                                 .c_str(),
                             f.c_str());
}

void test_second_pass_with_the_limit_matches_the_first() {
    writeQuarters(kNov8, kNov10 + 6 * kH);
    Rig rig;
    rig.history.poll(static_cast<time_t>(kNov10 + 6 * kH), true); // rebuilds Nov 7 (partial) and Nov 8, Nov 9
    size_t first_bytes = 0, second_bytes = 0;
    uint32_t limit = 0, end = 0;
    std::string first, second;
    TEST_ASSERT_EQUAL(0, static_cast<int>(rig.history.dailyCsv(true, UINT32_MAX, &collectText, &first,
                                                               first_bytes, limit)));
    TEST_ASSERT_EQUAL_UINT32(kNov10 + 5 * kH, limit);
    // A day closing between the passes does not change the second pass.
    QuarterHourRow::SpanRow later;
    later.start_epoch = limit;
    later.end_epoch = limit + 24 * kH;
    later.metrics[TEMP] = quarter(limit).metrics[TEMP];
    String extra;
    TEST_ASSERT_EQUAL(0, static_cast<int>(QuarterHourRow::appendSpanRow(later, extra)));
    g_root->write(kDays, g_root->read(kDays) + extra.c_str());
    TEST_ASSERT_EQUAL(0, static_cast<int>(rig.history.dailyCsv(true, limit, &collectText, &second,
                                                               second_bytes, end)));
    TEST_ASSERT_EQUAL_STRING(first.c_str(), second.c_str());
    TEST_ASSERT_EQUAL_UINT32(first_bytes, second_bytes);
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_daily_csv_uses_the_upstream_format);
    RUN_TEST(test_second_pass_with_the_limit_matches_the_first);
    return UNITY_END();
}
