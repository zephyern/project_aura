// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

// The upstream daily history (DailyExtremaHistory) always runs; the long-term
// history (LongHistory) runs beside it while the history log is on. Both
// write the SD card through SdCardManager's one file lock, so their writes
// never interleave: running them on two threads at once leaves exactly the
// files that running them one after the other leaves. The log switching on
// and off does not touch the upstream history, and without a card neither
// writes anything.

#include <unity.h>

#include <stdlib.h>
#include <time.h>

#include <atomic>
#include <chrono>
#include <string>
#include <thread>

#include "ArduinoMock.h"
#include "SdTempRoot.h"
#include "core/LocalDate.h"
#include "core/Logger.h"
#include "core/WakePowerGuard.h"
#include "modules/ChartsHistory.h"
#include "modules/DailyExtremaHistory.h"
#include "modules/LongHistory.h"
#include "modules/LongHistoryFiles.h"
#include "modules/QuarterHourRow.h"
#include "modules/SdCardManager.h"

namespace {

constexpr uint32_t kNov1 = 1793491200; // 2026-11-01T00:00:00Z
constexpr uint32_t kDay = 86400;
constexpr uint32_t kQ = QuarterHourRow::kQuarterSeconds;
constexpr uint32_t kDays = 20;
constexpr uint32_t kEnd = kNov1 + kDays * kDay;
constexpr const char *kHourly = "/aura/history/hourly/2026-11.csv";
constexpr const char *kDaily = "/aura/history/days/2026.csv";
constexpr int TEMP = ChartsHistory::METRIC_TEMPERATURE;

std::atomic<time_t> g_epoch{0};
time_t nowEpoch() { return g_epoch.load(); }

// 15-minute files for every quarter in [kNov1, kEnd), as the logger leaves
// them; the long-term history's poll builds the hourly and daily files.
void writeQuarters(const SdTempRoot &root) {
    for (uint32_t day = kNov1; day < kEnd; day += kDay) {
        String text;
        QuarterHourRow::appendHeader(text);
        for (uint32_t t = day; t < day + kDay; t += kQ) {
            QuarterHourRow::Row r;
            r.start_epoch = t;
            HistoryAggregate &a = r.metrics[TEMP];
            a.count = 3;
            a.sum = 60.0;
            a.min = 20.0f;
            a.max = 20.0f;
            a.min_epoch = t;
            a.max_epoch = t;
            TEST_ASSERT_EQUAL(0, static_cast<int>(QuarterHourRow::appendRow(r, text)));
        }
        uint32_t key = 0;
        char path[LongHistoryFiles::kPathCapacity];
        TEST_ASSERT_TRUE(LocalDate::utcDayKey(static_cast<time_t>(day), key));
        TEST_ASSERT_TRUE(LongHistoryFiles::quarterFilePath(key, path));
        root.write(path, text.c_str());
    }
}

SensorData reading(uint32_t day) {
    SensorData data;
    data.co2_valid = true;
    data.co2 = static_cast<int>(500 + day);
    data.temp_valid = true;
    data.temperature = 18.0f + static_cast<float>(day % 5);
    data.pm25_valid = true;
    data.pm25 = 3.0f;
    return data;
}

// What the main loop does for the upstream daily history: one reading at
// noon of each day (each new day closes the one before into daily.csv),
// then the state save.
void runDaily(DailyExtremaHistory &daily, uint32_t first_day, uint32_t days) {
    for (uint32_t d = first_day; d < first_day + days; ++d) {
        const uint32_t ms = d * 1000U * 3600U;
        g_epoch.store(static_cast<time_t>(kNov1 + d * kDay + kDay / 2));
        daily.update(reading(d), ms);
        daily.poll(ms);
        daily.flush();
    }
}

struct Rig {
    SdTempRoot root;
    SdCardManager sd;
    ChartsHistory charts;
    LongHistory history{sd};
    DailyExtremaHistory daily;
    explicit Rig(bool card = true) {
        if (card) {
            root.mount(sd);
            writeQuarters(root);
        }
        daily.begin(sd, true);
        TEST_ASSERT_TRUE(history.attach(charts));
        TEST_ASSERT_TRUE(history.setEnabled(true));
    }
    void pollLong() { history.poll(static_cast<time_t>(kEnd), true, LongHistory::Space{}); }
};

} // namespace

void setUp() {
    setMillis(0);
    WakePowerGuard::resetForTest();
    Logger::resetRecentForTest();
    setenv("TZ", "UTC0", 1);
    tzset();
    DailyExtremaHistory::setNowEpochFn(&nowEpoch);
}

void tearDown() {
    DailyExtremaHistory::setNowEpochFn(nullptr);
    WakePowerGuard::resetForTest();
}

// Both at once on two threads leave byte for byte what one after the other
// leaves: no write of one landed inside a write of the other.
void test_both_histories_write_together_without_interleaving() {
    Rig alone;
    runDaily(alone.daily, 0, kDays);
    alone.pollLong();
    TEST_ASSERT_TRUE(alone.daily.lastWriteOk());

    Rig together;
    std::thread long_writer([&] { together.pollLong(); });
    std::thread daily_writer([&] { runDaily(together.daily, 0, kDays); });
    long_writer.join();
    daily_writer.join();
    TEST_ASSERT_TRUE(together.daily.lastWriteOk());

    const char *files[] = {DailyExtremaHistory::kDailyCsvPath, kHourly, kDaily};
    for (const char *path : files) {
        TEST_ASSERT_TRUE_MESSAGE(alone.root.exists(path), path);
        TEST_ASSERT_TRUE_MESSAGE(together.root.exists(path), path);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(alone.root.read(path).c_str(), together.root.read(path).c_str(), path);
    }
    // 20 noon readings close 19 days.
    const std::string csv = together.root.read(DailyExtremaHistory::kDailyCsvPath);
    size_t temperature_rows = 0;
    for (size_t at = csv.find(",temperature,"); at != std::string::npos; at = csv.find(",temperature,", at + 1)) {
        ++temperature_rows;
    }
    TEST_ASSERT_EQUAL_UINT32(kDays - 1, temperature_rows);
}

// While something else holds the card's file lock, neither history writes;
// both write once it is released.
void test_held_card_lock_holds_both_histories() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.sd.acquireFileAccess(5000));
    std::thread writers([&] {
        std::thread long_writer([&] { rig.pollLong(); });
        runDaily(rig.daily, 0, 2);
        long_writer.join();
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    TEST_ASSERT_FALSE(rig.root.exists(DailyExtremaHistory::kDailyCsvPath));
    TEST_ASSERT_FALSE(rig.root.exists(kHourly));
    rig.sd.releaseFileAccess();
    writers.join();
    TEST_ASSERT_TRUE(rig.daily.lastWriteOk());
    TEST_ASSERT_TRUE(rig.root.exists(DailyExtremaHistory::kDailyCsvPath));
    TEST_ASSERT_TRUE(rig.root.exists(kHourly));
}

// The log going off and on again (FeatureSettings does this at once) never
// stops the upstream daily history: it keeps closing days the whole time.
void test_log_off_and_on_leaves_the_upstream_history_running() {
    Rig rig;
    runDaily(rig.daily, 0, 3);
    TEST_ASSERT_TRUE(rig.history.setEnabled(false));
    TEST_ASSERT_FALSE(rig.history.enabled());
    runDaily(rig.daily, 3, 3);
    rig.pollLong(); // off: writes nothing
    TEST_ASSERT_FALSE(rig.root.exists(kHourly));
    TEST_ASSERT_TRUE(rig.history.setEnabled(true));
    runDaily(rig.daily, 6, 3);
    rig.pollLong();
    TEST_ASSERT_TRUE(rig.root.exists(kHourly));
    TEST_ASSERT_TRUE(rig.daily.lastWriteOk());
    const std::string csv = rig.root.read(DailyExtremaHistory::kDailyCsvPath);
    size_t temperature_rows = 0;
    for (size_t at = csv.find(",temperature,"); at != std::string::npos; at = csv.find(",temperature,", at + 1)) {
        ++temperature_rows;
    }
    TEST_ASSERT_EQUAL_UINT32(8, temperature_rows); // 9 noon readings close 8 days
}

// No card: neither history writes anything.
void test_no_card_neither_history_writes() {
    Rig rig(false);
    runDaily(rig.daily, 0, 3);
    rig.pollLong();
    TEST_ASSERT_FALSE(rig.root.exists("/aura"));
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_both_histories_write_together_without_interleaving);
    RUN_TEST(test_held_card_lock_holds_both_histories);
    RUN_TEST(test_log_off_and_on_leaves_the_upstream_history_running);
    RUN_TEST(test_no_card_neither_history_writes);
    return UNITY_END();
}
