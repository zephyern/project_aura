// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

// DailyHistorySwitch: the history log turns on and off with no restart, and
// only the history that runs writes the SD card. Every write to the card is
// recorded by path, so the tests can see which history wrote it.
//
// Limit: host builds have no FreeRTOS, so the histories' locks are no-ops
// here and two tasks are never run at once. What these tests prove is the
// order: the history stopping has written its last save and writes nothing
// more before the other starts. On the device the switch's own mutex and each
// history's lock serialize the rest.

#include <unity.h>

#include <stdlib.h>
#include <time.h>

#include <string>
#include <vector>

#include "ArduinoMock.h"
#include "SdTempRoot.h"
#include "core/Logger.h"
#include "core/LocalDate.h"
#include "core/WakePowerGuard.h"
#include "modules/ChartsHistory.h"
#include "modules/DailyExtremaHistory.h"
#include "modules/DailyHistorySwitch.h"
#include "modules/LongHistory.h"
#include "modules/LongHistoryFiles.h"
#include "modules/QuarterHourRow.h"
#include "modules/SdCardManager.h"

namespace {

constexpr uint32_t kNov8 = 1794096000;   // 2026-11-08T00:00:00Z
constexpr uint32_t kNov10 = 1794268800;  // 2026-11-10T00:00:00Z
constexpr uint32_t kQ = QuarterHourRow::kQuarterSeconds;
constexpr uint32_t kH = 3600;
constexpr time_t kJuneNoon = 1782561600;  // 2026-06-27T12:00:00Z
constexpr const char *kNewYork = "EST5EDT,M3.2.0,M11.1.0";

time_t g_now = kJuneNoon;
time_t mockNow() { return g_now; }

// The card as both histories see it: every call goes to the SD card manager,
// and each write, append, truncate or removal is recorded by path.
class RecordingStorage : public DailyHistoryStorage {
public:
    explicit RecordingStorage(SdCardManager &inner) : inner_(inner) {}
    std::vector<std::string> writes;

    bool isReady() const override { return inner_.isReady(); }
    bool optionalCardAbsent() const override { return inner_.optionalCardAbsent(); }
    void noteHistorySessionReady() override { inner_.noteHistorySessionReady(); }
    bool fileInfo(const char *path, bool &exists, size_t &out_size) const override {
        return inner_.fileInfo(path, exists, out_size);
    }
    bool fileExists(const char *path) const override { return inner_.fileExists(path); }
    bool fileSize(const char *path, size_t &out_size) const override { return inner_.fileSize(path, out_size); }
    bool appendText(const char *path, const char *text) override {
        writes.push_back(path);
        return inner_.appendText(path, text);
    }
    bool appendUniqueTextBlockAtomic(const char *path, const char *prefix, const char *header,
                                     const char *block) override {
        writes.push_back(path);
        return inner_.appendUniqueTextBlockAtomic(path, prefix, header, block);
    }
    bool removeDailyCsvRowsOnOrAfterAtomic(const char *path, const char *cutoff_iso_day) override {
        writes.push_back(path);
        return inner_.removeDailyCsvRowsOnOrAfterAtomic(path, cutoff_iso_day);
    }
    bool readBinary(const char *path, void *out, size_t len, size_t &out_len) const override {
        return inner_.readBinary(path, out, len, out_len);
    }
    bool readRange(const char *path, size_t offset, void *out, size_t len, size_t &out_len) const override {
        return inner_.readRange(path, offset, out, len, out_len);
    }
    bool writeBinaryAtomic(const char *path, const void *data, size_t len) override {
        writes.push_back(path);
        return inner_.writeBinaryAtomic(path, data, len);
    }
    bool truncateAtomic(const char *path, size_t keep_len) override {
        writes.push_back(path);
        return inner_.truncateAtomic(path, keep_len);
    }
    bool removeFile(const char *path) override {
        writes.push_back(path);
        return inner_.removeFile(path);
    }
    DirListResult listDir(const char *path, DirEntryFn fn, void *context) const override {
        return inner_.listDir(path, fn, context);
    }
    DirRemoveResult removeEmptyDir(const char *path) override {
        writes.push_back(path);
        return inner_.removeEmptyDir(path);
    }
    DailyStorageFailureKind lastFailureKind() const override { return inner_.lastFailureKind(); }

private:
    SdCardManager &inner_;
};

// The upstream daily history's files; everything else under /aura/history
// belongs to the long-term history.
bool isUpstreamPath(const std::string &path) {
    return path == DailyExtremaHistory::kDailyCsvPath || path == DailyExtremaHistory::kLegacyStatePath ||
           path == DailyExtremaHistory::kStatePathA || path == DailyExtremaHistory::kStatePathB;
}

size_t countUpstream(const std::vector<std::string> &writes) {
    size_t n = 0;
    for (const std::string &path : writes) n += isUpstreamPath(path) ? 1 : 0;
    return n;
}

void takeIntervals(const ChartsHistory::CompletedInterval &, void *) {}

QuarterHourRow::Row quarter(uint32_t start) {
    QuarterHourRow::Row r;
    r.start_epoch = start;
    HistoryAggregate &a = r.metrics[ChartsHistory::METRIC_TEMPERATURE];
    a.count = 3;
    a.sum = 60.0;
    a.min = 20.0f;
    a.max = 20.0f;
    a.min_epoch = start;
    a.max_epoch = start;
    return r;
}

struct Rig {
    SdTempRoot root;
    SdCardManager sd;
    RecordingStorage card{sd};
    ChartsHistory charts;
    LongHistory long_history{card};
    DailyExtremaHistory daily;
    DailyHistorySwitch history_switch{long_history, daily, card};

    explicit Rig(bool mounted = true) {
        if (mounted) root.mount(sd);
    }

    // 15-minute files for Nov 8 and 9, written straight to the card (not
    // recorded), so the long-term history has days and hours to build.
    void writeQuarterFiles() {
        for (uint32_t day = kNov8; day < kNov10; day += 86400) {
            String text;
            QuarterHourRow::appendHeader(text);
            for (uint32_t t = day; t < day + 86400; t += kQ) {
                TEST_ASSERT_EQUAL(0, static_cast<int>(QuarterHourRow::appendRow(quarter(t), text)));
            }
            uint32_t key = 0;
            char path[LongHistoryFiles::kPathCapacity];
            TEST_ASSERT_TRUE(LocalDate::utcDayKey(static_cast<time_t>(day), key));
            TEST_ASSERT_TRUE(LongHistoryFiles::quarterFilePath(key, path));
            root.write(path, text.c_str());
        }
    }

    // What the main loop does for each history: feed the upstream one a day
    // of readings and its save, and poll the long-term one.
    void runUpstream() {
        SensorData data{};
        data.co2_valid = true;
        data.co2 = 600;
        data.temp_valid = true;
        data.temperature = 21.0f;
        daily.update(data, getMillis());
        g_now += 86400;
        advanceMillis(86400UL * 1000UL);
        daily.update(data, getMillis());
        daily.flush();
    }
    void runLong() { long_history.poll(static_cast<time_t>(kNov10 + 6 * kH), true, LongHistory::Space{}); }
};

}  // namespace

void setUp() {
    setMillis(0);
    g_now = kJuneNoon;
    DailyExtremaHistory::setNowEpochFn(&mockNow);
    WakePowerGuard::resetForTest();
    Logger::resetRecentForTest();
    setenv("TZ", kNewYork, 1);
    tzset();
}

void tearDown() {
    DailyExtremaHistory::setNowEpochFn(nullptr);
    WakePowerGuard::resetForTest();
}

void test_starts_the_history_the_setting_asks_for() {
    {
        Rig rig;
        rig.history_switch.begin(rig.charts, false, true, StorageHealth::kDefaultFullAction);
        TEST_ASSERT_TRUE(rig.history_switch.upstreamOn());
        TEST_ASSERT_FALSE(rig.history_switch.logOn());
        TEST_ASSERT_FALSE(rig.long_history.enabled());
        // Attached anyway, so turning it on needs no restart.
        TEST_ASSERT_TRUE(rig.long_history.attached());
    }
    Rig rig;
    rig.history_switch.begin(rig.charts, true, true, StorageHealth::kDefaultFullAction);
    TEST_ASSERT_FALSE(rig.history_switch.upstreamOn());
    TEST_ASSERT_TRUE(rig.history_switch.logOn());
    TEST_ASSERT_TRUE(rig.long_history.enabled());
}

void test_on_off_on_with_no_restart() {
    Rig rig;
    rig.history_switch.begin(rig.charts, false, true, StorageHealth::kDefaultFullAction);
    for (int round = 0; round < 2; ++round) {
        TEST_ASSERT_EQUAL(static_cast<int>(DailyHistorySwitch::Result::Switched),
                          static_cast<int>(rig.history_switch.apply(true, StorageHealth::kDefaultFullAction)));
        TEST_ASSERT_TRUE(rig.history_switch.logOn());
        TEST_ASSERT_TRUE(rig.long_history.enabled());
        TEST_ASSERT_FALSE(rig.history_switch.upstreamOn());
        // Asking again changes nothing.
        TEST_ASSERT_EQUAL(static_cast<int>(DailyHistorySwitch::Result::Switched),
                          static_cast<int>(rig.history_switch.apply(true, StorageHealth::kDefaultFullAction)));
        TEST_ASSERT_TRUE(rig.history_switch.logOn());
        TEST_ASSERT_EQUAL(static_cast<int>(DailyHistorySwitch::Result::Switched),
                          static_cast<int>(rig.history_switch.apply(false, StorageHealth::kDefaultFullAction)));
        TEST_ASSERT_FALSE(rig.history_switch.logOn());
        TEST_ASSERT_FALSE(rig.long_history.enabled());
        TEST_ASSERT_TRUE(rig.history_switch.upstreamOn());
    }
}

// The card-full action reaches the long-term history at once.
void test_card_full_action_applies_at_once() {
    Rig rig;
    rig.history_switch.begin(rig.charts, true, true, StorageHealth::FullAction::AutoDelete);
    TEST_ASSERT_EQUAL(static_cast<int>(StorageHealth::FullAction::AutoDelete),
                      static_cast<int>(rig.long_history.fullAction()));
    rig.history_switch.setFullAction(StorageHealth::FullAction::StopRecording);
    TEST_ASSERT_EQUAL(static_cast<int>(StorageHealth::FullAction::StopRecording),
                      static_cast<int>(rig.long_history.fullAction()));
}

// Only the running history writes, through on, off and on again; the one
// stopping saves what it held before the other starts.
void test_only_the_running_history_writes() {
    Rig rig;
    rig.writeQuarterFiles();
    rig.history_switch.begin(rig.charts, false, true, StorageHealth::kDefaultFullAction);

    // Off: the upstream history writes; the long-term one writes nothing.
    rig.runUpstream();
    TEST_ASSERT_TRUE(countUpstream(rig.card.writes) > 0);
    TEST_ASSERT_EQUAL(rig.card.writes.size(), countUpstream(rig.card.writes));
    rig.card.writes.clear();
    rig.runLong();
    TEST_ASSERT_EQUAL(0, rig.card.writes.size());

    // A reading not yet saved, then on: the stop writes only upstream files,
    // and after it the upstream history writes nothing even if fed.
    SensorData data{};
    data.co2_valid = true;
    data.co2 = 900;
    g_now += 60;
    rig.daily.update(data, getMillis());
    rig.card.writes.clear();
    TEST_ASSERT_EQUAL(static_cast<int>(DailyHistorySwitch::Result::Switched),
                      static_cast<int>(rig.history_switch.apply(true, StorageHealth::kDefaultFullAction)));
    TEST_ASSERT_EQUAL(rig.card.writes.size(), countUpstream(rig.card.writes));
    rig.card.writes.clear();
    rig.runUpstream();
    TEST_ASSERT_EQUAL(0, rig.card.writes.size());

    // On: the long-term history writes, none of it upstream files.
    rig.runLong();
    TEST_ASSERT_TRUE(rig.card.writes.size() > 0);
    TEST_ASSERT_EQUAL(0, countUpstream(rig.card.writes));
    rig.card.writes.clear();

    // Off again: the long-term history writes nothing; the upstream one does.
    TEST_ASSERT_EQUAL(static_cast<int>(DailyHistorySwitch::Result::Switched),
                      static_cast<int>(rig.history_switch.apply(false, StorageHealth::kDefaultFullAction)));
    TEST_ASSERT_EQUAL(0, rig.card.writes.size());
    rig.runLong();
    TEST_ASSERT_EQUAL(0, rig.card.writes.size());
    rig.runUpstream();
    TEST_ASSERT_TRUE(rig.card.writes.size() > 0);
    TEST_ASSERT_EQUAL(rig.card.writes.size(), countUpstream(rig.card.writes));
}

// No SD card: the switch itself still switches (the card check that refuses
// turning things on lives in FeatureSettings), and nothing is written.
void test_no_card_switches_and_writes_nothing() {
    Rig rig(false);
    TEST_ASSERT_FALSE(rig.history_switch.cardReady());
    rig.history_switch.begin(rig.charts, false, true, StorageHealth::kDefaultFullAction);
    rig.runUpstream();
    TEST_ASSERT_EQUAL(static_cast<int>(DailyHistorySwitch::Result::Switched),
                      static_cast<int>(rig.history_switch.apply(true, StorageHealth::kDefaultFullAction)));
    rig.runLong();
    TEST_ASSERT_EQUAL(static_cast<int>(DailyHistorySwitch::Result::Switched),
                      static_cast<int>(rig.history_switch.apply(false, StorageHealth::kDefaultFullAction)));
    rig.runUpstream();
    TEST_ASSERT_EQUAL(0, rig.card.writes.size());
}

// A clear running: the switch is refused both ways and what ran keeps running.
void test_busy_history_keeps_what_runs() {
    Rig rig;
    rig.history_switch.begin(rig.charts, false, true, StorageHealth::kDefaultFullAction);
    rig.long_history.setOperationRunningForTest(true);
    TEST_ASSERT_EQUAL(static_cast<int>(DailyHistorySwitch::Result::Busy),
                      static_cast<int>(rig.history_switch.apply(true, StorageHealth::kDefaultFullAction)));
    TEST_ASSERT_TRUE(rig.history_switch.upstreamOn());
    TEST_ASSERT_FALSE(rig.history_switch.logOn());
    TEST_ASSERT_FALSE(rig.long_history.enabled());
    // The upstream history was put back and still writes.
    rig.card.writes.clear();
    rig.runUpstream();
    TEST_ASSERT_TRUE(countUpstream(rig.card.writes) > 0);
    rig.long_history.setOperationRunningForTest(false);

    TEST_ASSERT_EQUAL(static_cast<int>(DailyHistorySwitch::Result::Switched),
                      static_cast<int>(rig.history_switch.apply(true, StorageHealth::kDefaultFullAction)));
    rig.long_history.setOperationRunningForTest(true);
    TEST_ASSERT_EQUAL(static_cast<int>(DailyHistorySwitch::Result::Busy),
                      static_cast<int>(rig.history_switch.apply(false, StorageHealth::kDefaultFullAction)));
    TEST_ASSERT_TRUE(rig.history_switch.logOn());
    TEST_ASSERT_FALSE(rig.history_switch.upstreamOn());
    rig.long_history.setOperationRunningForTest(false);
    TEST_ASSERT_TRUE(rig.long_history.enabled());
}

// The long-term history cannot attach (the charts listener is taken): with
// the log saved on, no daily history runs; turning it on is refused; off
// starts the upstream history.
void test_log_that_cannot_attach() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.charts.setIntervalListener(&takeIntervals, nullptr));
    rig.history_switch.begin(rig.charts, true, true, StorageHealth::kDefaultFullAction);
    TEST_ASSERT_TRUE(rig.history_switch.unavailable());
    TEST_ASSERT_FALSE(rig.history_switch.logOn());
    TEST_ASSERT_FALSE(rig.history_switch.upstreamOn());
    TEST_ASSERT_EQUAL(static_cast<int>(DailyHistorySwitch::Result::Unavailable),
                      static_cast<int>(rig.history_switch.apply(true, StorageHealth::kDefaultFullAction)));
    TEST_ASSERT_EQUAL(static_cast<int>(DailyHistorySwitch::Result::Switched),
                      static_cast<int>(rig.history_switch.apply(false, StorageHealth::kDefaultFullAction)));
    TEST_ASSERT_TRUE(rig.history_switch.upstreamOn());
    TEST_ASSERT_EQUAL(static_cast<int>(DailyHistorySwitch::Result::Unavailable),
                      static_cast<int>(rig.history_switch.apply(true, StorageHealth::kDefaultFullAction)));
    TEST_ASSERT_TRUE(rig.history_switch.upstreamOn());
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_starts_the_history_the_setting_asks_for);
    RUN_TEST(test_on_off_on_with_no_restart);
    RUN_TEST(test_card_full_action_applies_at_once);
    RUN_TEST(test_only_the_running_history_writes);
    RUN_TEST(test_no_card_switches_and_writes_nothing);
    RUN_TEST(test_busy_history_keeps_what_runs);
    RUN_TEST(test_log_that_cannot_attach);
    return UNITY_END();
}
