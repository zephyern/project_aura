// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include <unity.h>

#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <string>
#include <vector>

#include "ArduinoMock.h"
#include "SdTempRoot.h"
#include "core/Logger.h"
#include "core/WakePowerGuard.h"
#include "core/LocalDate.h"
#include "modules/ChartsHistory.h"
#include "modules/LongHistory.h"
#include "modules/LongHistoryFiles.h"
#include "modules/SdCardManager.h"
#include "modules/StorageManager.h"
#include "ui/ChartPeriod.h"
#include "ui/LongChartLoad.h"
#include "ui/LongChartSeries.h"

namespace {

constexpr uint32_t kNov8 = 1794096000;  // 2026-11-08T00:00:00Z
constexpr uint32_t kNov9 = 1794182400;  // 2026-11-09T00:00:00Z
constexpr uint32_t kNov10 = 1794268800; // 2026-11-10T00:00:00Z
constexpr uint32_t kQ = QuarterHourRow::kQuarterSeconds;
constexpr uint32_t kH = 3600;
constexpr const char *kNewYork = "EST5EDT,M3.2.0,M11.1.0";
constexpr const char *kDays = "/aura/history/days/2026.csv";
constexpr const char *kQ8 = "/aura/history/15min/2026/11/2026-11-08.csv";
constexpr const char *kQ9 = "/aura/history/15min/2026/11/2026-11-09.csv";
constexpr const char *kQ10 = "/aura/history/15min/2026/11/2026-11-10.csv";
constexpr const char *kHourly = "/aura/history/hourly/2026-11.csv";
constexpr int TEMP = ChartsHistory::METRIC_TEMPERATURE;
constexpr int CO2 = ChartsHistory::METRIC_CO2;
constexpr int OUTDOOR = ChartsHistory::METRIC_OUTDOOR_TEMP;

SdTempRoot *g_root = nullptr;

void setAggregate(HistoryAggregate &a, uint32_t start, float value) {
    a.count = 3;
    a.sum = 3.0 * value;
    a.min = value;
    a.max = value;
    a.min_epoch = start;
    a.max_epoch = start;
}

QuarterHourRow::Row quarter(uint32_t start, float value = 20.0f) {
    QuarterHourRow::Row r;
    r.start_epoch = start;
    setAggregate(r.metrics[TEMP], start, value);
    return r;
}

// A row with three metrics for the multi-sensor chart: temperature `value`,
// CO2 400 + value and the outdoor temperature value - 30 from the weather API.
QuarterHourRow::Row multiQuarter(uint32_t start, float value) {
    QuarterHourRow::Row r = quarter(start, value);
    setAggregate(r.metrics[CO2], start, 400.0f + value);
    setAggregate(r.metrics[OUTDOOR], start, value - 30.0f);
    r.metrics[OUTDOOR].source = ChartsHistory::OUTDOOR_SOURCE_API;
    return r;
}

// 15-minute files with a row every quarter in [from, to), each reading
// `value_at(start)` (20 when null).
void writeQuarters(uint32_t from, uint32_t to, float (*value_at)(uint32_t) = nullptr, bool multi = false) {
    for (uint32_t day = from - from % 86400; day < to; day += 86400) {
        String text;
        QuarterHourRow::appendHeader(text);
        for (uint32_t t = std::max(day, from); t < std::min(day + 86400, to); t += kQ) {
            const float value = value_at ? value_at(t) : 20.0f;
            const QuarterHourRow::Row row = multi ? multiQuarter(t, value) : quarter(t, value);
            TEST_ASSERT_EQUAL(0, static_cast<int>(QuarterHourRow::appendRow(row, text)));
        }
        uint32_t key = 0;
        char path[LongHistoryFiles::kPathCapacity];
        TEST_ASSERT_TRUE(LocalDate::utcDayKey(static_cast<time_t>(day), key));
        TEST_ASSERT_TRUE(LongHistoryFiles::quarterFilePath(key, path));
        g_root->write(path, text.c_str());
    }
}

std::vector<QuarterHourRow::Row> g_rows;
bool collectRow(const QuarterHourRow::Row &row, size_t, void *) {
    g_rows.push_back(row);
    return true;
}
std::vector<QuarterHourRow::Row> quarters(SdCardManager &sd, const char *path) {
    g_rows.clear();
    LongHistoryFiles::ReadStats st;
    TEST_ASSERT_EQUAL(static_cast<int>(LongHistoryFiles::ReadResult::Read),
                      static_cast<int>(LongHistoryFiles::readQuarterFile(sd, path, &collectRow, nullptr, st)));
    return g_rows;
}
std::vector<QuarterHourRow::SpanRow> g_spans;
bool collectSpan(const QuarterHourRow::SpanRow &row, size_t, void *) {
    g_spans.push_back(row);
    return true;
}
std::vector<QuarterHourRow::SpanRow> spans(SdCardManager &sd, const char *path) {
    g_spans.clear();
    LongHistoryFiles::ReadStats st;
    TEST_ASSERT_EQUAL(static_cast<int>(LongHistoryFiles::ReadResult::Read),
                      static_cast<int>(LongHistoryFiles::readSpanFile(sd, path, &collectSpan, nullptr, st)));
    return g_spans;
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

const LongHistory::OpResult *find(const LongHistory::OpResults &r, const char *path) {
    for (const auto &item : r.items) {
        if (item.path == path) return &item;
    }
    return nullptr;
}

time_t g_chart_epoch = 0;
time_t chartNow() { return g_chart_epoch; }

// Readings every minute from `from` to `to` (seconds, `to` excluded), as the
// main loop gives ChartsHistory; each completed 5-minute interval reaches
// the long history's logger through the charts listener.
void feedCharts(ChartsHistory &charts, StorageManager &storage, uint32_t from, uint32_t to) {
    SensorData d;
    d.temp_valid = true;
    d.temperature = 20.0f;
    for (uint32_t t = from; t < to; t += 60) {
        g_chart_epoch = static_cast<time_t>(t);
        setMillis(static_cast<uint32_t>((t - kNov10) * 1000ULL));
        charts.update(d, storage, false, true, ChartsHistory::metricBit(ChartsHistory::METRIC_TEMPERATURE));
    }
}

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

// The first day is the earliest local day of any long-term record.
void test_first_day_is_the_earliest_local_day() {
    writeQuarters(kNov8, kNov10 + 6 * kH);
    Rig rig;
    rig.history.poll(static_cast<time_t>(kNov10 + 6 * kH), true, LongHistory::Space{});
    TEST_ASSERT_TRUE(g_root->exists(kHourly));
    TEST_ASSERT_TRUE(g_root->exists(kDays));
    char first[16] = {};
    TEST_ASSERT_TRUE(rig.history.firstDay(first, sizeof(first)));
    TEST_ASSERT_EQUAL_STRING("2026-11-07", first);
}

void test_clear_today_cuts_only_today_across_two_utc_files() {
    // Now: Nov 10 02:00Z = Nov 9 21:00 in New York; today began Nov 9 05:00Z.
    const uint32_t now = kNov10 + 2 * kH;
    const uint32_t midnight = kNov9 + 5 * kH;
    writeQuarters(kNov8, now);
    Rig rig;
    rig.history.poll(static_cast<time_t>(now), true, LongHistory::Space{});
    const std::string before8 = g_root->read(kQ8);

    LongHistory::OpResults r;
    TEST_ASSERT_EQUAL(static_cast<int>(LongHistory::OpStatus::Done),
                      static_cast<int>(rig.history.clearToday(static_cast<time_t>(now), r)));
    TEST_ASSERT_TRUE(r.ok());
    TEST_ASSERT_TRUE(find(r, kQ9)->removed);
    TEST_ASSERT_TRUE(find(r, kQ10)->removed);
    TEST_ASSERT_NULL(find(r, kQ8)); // not touched, not listed
    TEST_ASSERT_EQUAL_STRING(before8.c_str(), g_root->read(kQ8).c_str());
    const auto nov9 = quarters(rig.sd, kQ9);
    TEST_ASSERT_EQUAL_UINT32(5 * 4, nov9.size());
    TEST_ASSERT_EQUAL_UINT32(midnight - kQ, nov9.back().start_epoch);
    TEST_ASSERT_EQUAL_UINT32(0, quarters(rig.sd, kQ10).size());

    // Summaries keep everything before midnight and are rebuilt up to it.
    rig.history.poll(static_cast<time_t>(now), true, LongHistory::Space{});
    const auto hours = spans(rig.sd, kHourly);
    TEST_ASSERT_EQUAL_UINT32(midnight, hours.back().end_epoch);
    TEST_ASSERT_EQUAL_UINT32(kNov8, hours.front().start_epoch);
    const auto days = spans(rig.sd, kDays);
    TEST_ASSERT_EQUAL_UINT32(midnight, days.back().end_epoch);
}

std::vector<QuarterHourRow::SpanRow> g_chart;
void collectChart(const QuarterHourRow::SpanRow &row, void *) { g_chart.push_back(row); }

void test_hourly_chart_reads_the_range_and_the_hour_in_progress() {
    writeQuarters(kNov8, kNov10 + 6 * kH);
    Rig rig;
    rig.history.poll(static_cast<time_t>(kNov10 + 6 * kH), true, LongHistory::Space{});
    g_chart.clear();
    TEST_ASSERT_EQUAL(static_cast<int>(LongHistory::ChartRead::Read),
                      static_cast<int>(rig.history.hourlyChart(
                          LongHistory::ChartCaller::MainLoop, kNov9, kNov10, &collectChart, nullptr)));
    TEST_ASSERT_EQUAL_UINT32(24, g_chart.size());
    for (size_t i = 0; i < g_chart.size(); ++i) {
        TEST_ASSERT_EQUAL_UINT32(kNov9 + i * kH, g_chart[i].start_epoch);
        TEST_ASSERT_EQUAL_UINT32(12, g_chart[i].metrics[TEMP].count);
    }
    // Today: the closed hours plus the one still open, each exactly once.
    g_chart.clear();
    TEST_ASSERT_EQUAL(static_cast<int>(LongHistory::ChartRead::Read),
                      static_cast<int>(rig.history.hourlyChart(
                          LongHistory::ChartCaller::MainLoop, kNov10, kNov10 + 24 * kH, &collectChart, nullptr)));
    TEST_ASSERT_EQUAL_UINT32(6, g_chart.size());
    TEST_ASSERT_EQUAL_UINT32(kNov10 + 5 * kH, g_chart.back().start_epoch);
    uint32_t first = 0;
    TEST_ASSERT_TRUE(rig.history.firstDayKey(first));
    TEST_ASSERT_EQUAL_UINT32(20261107, first);
}

void test_daily_chart_reads_the_local_days_and_the_day_in_progress() {
    writeQuarters(kNov8, kNov10 + 6 * kH);
    Rig rig;
    rig.history.poll(static_cast<time_t>(kNov10 + 6 * kH), true, LongHistory::Space{});
    // New York local days start at 05:00 UTC in November.
    constexpr uint32_t kLocalMidnight = 5 * kH;
    constexpr uint32_t kYear2026 = 1767243600; // 2026-01-01 00:00 EST
    constexpr uint32_t kYear2027 = 1798779600; // 2027-01-01 00:00 EST
    g_chart.clear();
    TEST_ASSERT_EQUAL(static_cast<int>(LongHistory::ChartRead::Read),
                      static_cast<int>(rig.history.dailyChart(
                          LongHistory::ChartCaller::MainLoop, kYear2026, kYear2027, &collectChart, nullptr)));
    // Nov 7 (from 19:00), Nov 8, Nov 9 from the year file, then Nov 10 still open.
    TEST_ASSERT_EQUAL_UINT32(4, g_chart.size());
    TEST_ASSERT_EQUAL_UINT32(kNov8 - 24 * kH + kLocalMidnight, g_chart[0].start_epoch);
    TEST_ASSERT_EQUAL_UINT32(kNov9 + kLocalMidnight, g_chart[2].start_epoch);
    TEST_ASSERT_EQUAL_UINT32(24 * 12, g_chart[2].metrics[TEMP].count);
    TEST_ASSERT_EQUAL_UINT32(kNov10 + kLocalMidnight, g_chart[3].start_epoch);
    // Only records starting inside the range.
    g_chart.clear();
    TEST_ASSERT_EQUAL(static_cast<int>(LongHistory::ChartRead::Read),
                      static_cast<int>(rig.history.dailyChart(
                          LongHistory::ChartCaller::MainLoop, kNov9 + kLocalMidnight, kNov10 + kLocalMidnight,
                                                              &collectChart, nullptr)));
    TEST_ASSERT_EQUAL_UINT32(1, g_chart.size());
    TEST_ASSERT_EQUAL_UINT32(kNov9 + kLocalMidnight, g_chart[0].start_epoch);
}

// 2026-11-01 00:00 EDT: the 25-hour day of the fall-back change.
constexpr uint32_t kNov1Local = kNov8 - 7 * 24 * kH + 4 * kH;

// Every reading of a local day is that day of the month.
float localDayOfMonth(uint32_t epoch) {
    const time_t t = static_cast<time_t>(epoch);
    tm local{};
    TEST_ASSERT_NOT_NULL(localtime_r(&t, &local));
    return static_cast<float>(local.tm_mday);
}

// The Month view as the device and the web dashboard load it
// (LongChartLoad::load): the hourly records feed the three-hour line and
// the daily records feed the one-day band, each through its own read.
// The 30 days ending Nov 30, 2026 in New York start with the 25-hour day,
// so band slots would mix two days if the band were cut from hourly records.
void test_month_line_reads_hourly_records_and_band_reads_daily_records() {
    writeQuarters(kNov1Local, kNov1Local + 49 * kH + 6 * kH, &localDayOfMonth);
    Rig rig;
    rig.history.poll(static_cast<time_t>(kNov1Local + 49 * kH + 6 * kH), true, LongHistory::Space{});
    const time_t nov30 = static_cast<time_t>(kNov1Local) + static_cast<time_t>(29 * 24 + 1) * kH + 8 * kH;
    LongChartSeries::Layout layout;
    TEST_ASSERT_TRUE(LongChartLoad::layout(LongChartLoad::Range::Month, 0, 0, nov30, layout));
    const uint32_t start = layout.start;
    TEST_ASSERT_EQUAL_UINT32(kNov1Local, start);
    // Both callers read the same chart (the web one only waits longer for the lock).
    const LongHistory::ChartCaller callers[] = {LongHistory::ChartCaller::MainLoop, LongHistory::ChartCaller::Web};
    for (LongHistory::ChartCaller caller : callers) {
        LongChartLoad::Chart chart;
        TEST_ASSERT_EQUAL(static_cast<int>(LongChartLoad::Status::Ready),
                          static_cast<int>(LongChartLoad::load(LongChartLoad::Range::Month, rig.history, caller,
                                                               layout, LongChartLoad::Metric{TEMP, false, 0},
                                                               chart)));
        TEST_ASSERT_EQUAL_UINT32(start, chart.line_grid.first_start);
        TEST_ASSERT_EQUAL_UINT32(LongChartSeries::kMonthLineSlotSeconds, chart.line_grid.slot_seconds);
        TEST_ASSERT_EQUAL_UINT32(LongChartSeries::kMonthBandSlotSeconds, chart.band_grid.slot_seconds);

        const std::vector<ChartPlot::Sample> &band_samples = chart.band;
        // 721 hours: 30 days and the extra hour, which leaves one empty last slot.
        TEST_ASSERT_EQUAL_UINT32(31, band_samples.size());
        TEST_ASSERT_EQUAL_UINT32(31, chart.band_spans.size());
        // Nov 1 and Nov 2 from the daily file, Nov 3 still in progress: one
        // day each, never a neighbour's hour.
        for (uint32_t day = 0; day < 3; ++day) {
            TEST_ASSERT_TRUE(band_samples[day].valid);
            TEST_ASSERT_EQUAL_FLOAT(static_cast<float>(day + 1), band_samples[day].low);
            TEST_ASSERT_EQUAL_FLOAT(static_cast<float>(day + 1), band_samples[day].high);
        }
        for (uint32_t day = 3; day < band_samples.size(); ++day) TEST_ASSERT_FALSE(band_samples[day].valid);
        // The first band step covers the 25-hour local day.
        TEST_ASSERT_TRUE(chart.band_spans[0].valid);
        TEST_ASSERT_EQUAL_UINT32(kNov1Local, chart.band_spans[0].start);
        TEST_ASSERT_EQUAL_UINT32(kNov1Local + 25 * kH, chart.band_spans[0].end);

        const std::vector<ChartPlot::Sample> &line_samples = chart.line;
        TEST_ASSERT_EQUAL_UINT32(241, line_samples.size());
        // The line keeps its three-hour points from the hourly records: after
        // the 25-hour day its slots run one hour ahead of local time, so slot 8
        // holds 23:00 on Nov 1 and the first two hours of Nov 2.
        TEST_ASSERT_EQUAL_FLOAT(1.0f, line_samples[0].mean);
        TEST_ASSERT_EQUAL_FLOAT(1.0f, line_samples[8].low);
        TEST_ASSERT_EQUAL_FLOAT(2.0f, line_samples[8].high);
        TEST_ASSERT_TRUE(line_samples[18].valid); // the hour in progress on Nov 3
        TEST_ASSERT_FALSE(line_samples[19].valid);
    }
}

// The multi-sensor chart's lines (LongChartLoad::loadLines): one read of
// the hourly records feeds every line of the Month view, each its own
// metric, and the outdoor line only takes records from its source.
void test_month_lines_read_each_metric_from_one_read() {
    writeQuarters(kNov1Local, kNov1Local + 49 * kH + 6 * kH, &localDayOfMonth, true);
    Rig rig;
    rig.history.poll(static_cast<time_t>(kNov1Local + 49 * kH + 6 * kH), true, LongHistory::Space{});
    const time_t nov30 = static_cast<time_t>(kNov1Local) + static_cast<time_t>(29 * 24 + 1) * kH + 8 * kH;
    LongChartSeries::Layout layout;
    TEST_ASSERT_TRUE(LongChartLoad::layout(LongChartLoad::Range::Month, 0, 0, nov30, layout));
    const LongChartLoad::Metric metrics[] = {
        {TEMP, false, 0},
        {CO2, false, 0},
        {OUTDOOR, true, ChartsHistory::OUTDOOR_SOURCE_API},
        {OUTDOOR, true, ChartsHistory::OUTDOOR_SOURCE_NONE}, // no record has it
    };
    LongChartLoad::Lines lines;
    TEST_ASSERT_EQUAL(static_cast<int>(LongChartLoad::Status::Ready),
                      static_cast<int>(LongChartLoad::loadLines(LongChartLoad::Range::Month, rig.history,
                                                                LongHistory::ChartCaller::MainLoop, layout, metrics,
                                                                4, lines)));
    TEST_ASSERT_EQUAL_UINT32(layout.start, lines.grid.first_start);
    TEST_ASSERT_EQUAL_UINT32(LongChartSeries::kMonthLineSlotSeconds, lines.grid.slot_seconds);
    TEST_ASSERT_EQUAL_UINT32(4, lines.lines.size());
    for (const auto &line : lines.lines) TEST_ASSERT_EQUAL_UINT32(241, line.size());
    // Slot 0 is Nov 1 00:00-03:00, every quarter reading 1.
    TEST_ASSERT_TRUE(lines.lines[0][0].valid);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, lines.lines[0][0].mean);
    TEST_ASSERT_EQUAL_FLOAT(401.0f, lines.lines[1][0].mean);
    TEST_ASSERT_EQUAL_FLOAT(-29.0f, lines.lines[2][0].mean);
    // The same slots as the one-line load: slot 8 spans Nov 1 and Nov 2.
    TEST_ASSERT_EQUAL_FLOAT(402.0f, lines.lines[1][8].high);
    TEST_ASSERT_EQUAL_FLOAT(-28.0f, lines.lines[2][8].high);
    TEST_ASSERT_TRUE(lines.lines[2][18].valid);
    TEST_ASSERT_FALSE(lines.lines[2][19].valid);
    for (const auto &sample : lines.lines[3]) TEST_ASSERT_FALSE(sample.valid);
}

// Year reads one daily point per line; no metrics is a caller error.
void test_year_lines_and_no_metric() {
    writeQuarters(kNov1Local, kNov1Local + 49 * kH + 6 * kH, &localDayOfMonth, true);
    Rig rig;
    rig.history.poll(static_cast<time_t>(kNov1Local + 49 * kH + 6 * kH), true, LongHistory::Space{});
    const time_t dec31 = static_cast<time_t>(kNov1Local) + static_cast<time_t>(60 * 24 + 1) * kH + 8 * kH;
    ChartPeriod::Navigator nav;
    uint32_t first = 0;
    TEST_ASSERT_TRUE(LongChartLoad::navigator(LongChartLoad::Range::Year, rig.history, dec31, nav, first));
    LongChartSeries::Layout year;
    TEST_ASSERT_TRUE(LongChartLoad::layout(LongChartLoad::Range::Year, 0, first, dec31, year));
    const LongChartLoad::Metric metrics[] = {{CO2, false, 0}, {OUTDOOR, true, ChartsHistory::OUTDOOR_SOURCE_API}};
    LongChartLoad::Lines lines;
    TEST_ASSERT_EQUAL(static_cast<int>(LongChartLoad::Status::Ready),
                      static_cast<int>(LongChartLoad::loadLines(LongChartLoad::Range::Year, rig.history,
                                                                LongHistory::ChartCaller::Web, year, metrics, 2,
                                                                lines)));
    TEST_ASSERT_EQUAL_UINT32(86400, lines.grid.slot_seconds);
    for (uint32_t day = 0; day < 3; ++day) {
        TEST_ASSERT_EQUAL_FLOAT(401.0f + static_cast<float>(day), lines.lines[0][304 + day].mean);
        TEST_ASSERT_EQUAL_FLOAT(-29.0f + static_cast<float>(day), lines.lines[1][304 + day].mean);
    }
    TEST_ASSERT_FALSE(lines.lines[0][303].valid);
    TEST_ASSERT_EQUAL(static_cast<int>(LongChartLoad::Status::Unreadable),
                      static_cast<int>(LongChartLoad::loadLines(LongChartLoad::Range::Year, rig.history,
                                                                LongHistory::ChartCaller::Web, year, metrics, 0,
                                                                lines)));
    TEST_ASSERT_TRUE(lines.lines.empty());
}

// The windows that can be shown: back to the 30 days holding the first
// record's day, forward to the 30 days ending today.
void test_month_navigator_runs_from_the_first_record_to_now() {
    writeQuarters(kNov1Local, kNov1Local + 6 * kH, &localDayOfMonth);
    Rig rig;
    rig.history.poll(static_cast<time_t>(kNov1Local + 6 * kH), true, LongHistory::Space{});
    ChartPeriod::Navigator nav;
    const time_t january = static_cast<time_t>(kNov1Local) + static_cast<time_t>(70) * 86400;
    uint32_t first = 1;
    TEST_ASSERT_TRUE(LongChartLoad::navigator(LongChartLoad::Range::Month, rig.history, january, nav, first));
    // 23:00 on Jan 9, 2027: window 0 is Dec 11 - Jan 9, -1 Nov 11 - Dec 10,
    // -2 Oct 12 - Nov 10, which holds Nov 1.
    TEST_ASSERT_EQUAL_INT32(-2, nav.oldest);
    TEST_ASSERT_EQUAL_INT32(0, nav.latest);
    TEST_ASSERT_EQUAL_INT32(nav.latest, nav.current);
    TEST_ASSERT_EQUAL_UINT32(0, first);
    ChartPeriod::Window oldest;
    TEST_ASSERT_TRUE(LongChartLoad::window(LongChartLoad::Range::Month, nav.oldest, january, oldest));
    TEST_ASSERT_EQUAL_UINT32(20261012U, oldest.first_day);
    TEST_ASSERT_EQUAL_UINT32(20261110U, oldest.last_day);
    TEST_ASSERT_FALSE(LongChartLoad::window(LongChartLoad::Range::Lifetime, 0, january, oldest));
    // Before the clock is set there is no window to show.
    TEST_ASSERT_FALSE(LongChartLoad::navigator(LongChartLoad::Range::Month, rig.history, 1000, nav, first));
}

// A window that starts before the first record: Oct 17 - Nov 15, 2026 at
// noon on Nov 15, with records from Nov 1 only. It is the oldest window, its
// days before Nov 1 are empty, and Nov 1 (the 25-hour day, in the middle of
// the window) is band slot 15.
void test_month_window_starting_before_the_first_record() {
    writeQuarters(kNov1Local, kNov1Local + 49 * kH + 6 * kH, &localDayOfMonth);
    Rig rig;
    rig.history.poll(static_cast<time_t>(kNov1Local + 49 * kH + 6 * kH), true, LongHistory::Space{});
    const time_t nov15 = static_cast<time_t>(kNov1Local) + static_cast<time_t>(14 * 24 + 1) * kH + 8 * kH;
    ChartPeriod::Navigator nav;
    uint32_t first = 1;
    TEST_ASSERT_TRUE(LongChartLoad::navigator(LongChartLoad::Range::Month, rig.history, nov15, nav, first));
    TEST_ASSERT_EQUAL_INT32(0, nav.oldest);
    TEST_ASSERT_EQUAL_INT32(0, nav.latest);
    ChartPeriod::Window window;
    TEST_ASSERT_TRUE(LongChartLoad::window(LongChartLoad::Range::Month, 0, nov15, window));
    TEST_ASSERT_EQUAL_UINT32(20261017U, window.first_day);
    TEST_ASSERT_EQUAL_UINT32(20261115U, window.last_day);
    LongChartSeries::Layout layout;
    TEST_ASSERT_TRUE(LongChartLoad::layout(LongChartLoad::Range::Month, 0, 0, nov15, layout));
    TEST_ASSERT_EQUAL_UINT32(window.start, layout.start);
    TEST_ASSERT_EQUAL_UINT32(window.end, layout.end);
    TEST_ASSERT_EQUAL_UINT32(kNov1Local - 15 * 24 * kH, layout.start); // 15 EDT days before Nov 1
    LongChartLoad::Chart chart;
    TEST_ASSERT_EQUAL(static_cast<int>(LongChartLoad::Status::Ready),
                      static_cast<int>(LongChartLoad::load(LongChartLoad::Range::Month, rig.history,
                                                           LongHistory::ChartCaller::MainLoop, layout,
                                                           LongChartLoad::Metric{TEMP, false, 0}, chart)));
    TEST_ASSERT_EQUAL_UINT32(31, chart.band.size()); // 721 hours
    for (uint32_t slot = 0; slot < 15; ++slot) TEST_ASSERT_FALSE(chart.band[slot].valid);
    for (uint32_t day = 0; day < 3; ++day) {
        TEST_ASSERT_TRUE(chart.band[15 + day].valid);
        TEST_ASSERT_EQUAL_FLOAT(static_cast<float>(day + 1), chart.band[15 + day].low);
    }
    TEST_ASSERT_TRUE(chart.band_spans[15].valid);
    TEST_ASSERT_EQUAL_UINT32(kNov1Local, chart.band_spans[15].start);
    TEST_ASSERT_EQUAL_UINT32(kNov1Local + 25 * kH, chart.band_spans[15].end);
    TEST_ASSERT_FALSE(chart.band[18].valid);
    TEST_ASSERT_FALSE(chart.line[15 * 8 - 1].valid); // the last three hours of Oct 31
    TEST_ASSERT_TRUE(chart.line[15 * 8].valid);       // the first three hours of Nov 1
}

// The Year view as the device and the web dashboard load it: one daily read
// feeds a line and a band of one point per local day.
void test_year_reads_one_point_per_day_from_the_daily_records() {
    writeQuarters(kNov1Local, kNov1Local + 49 * kH + 6 * kH, &localDayOfMonth);
    Rig rig;
    rig.history.poll(static_cast<time_t>(kNov1Local + 49 * kH + 6 * kH), true, LongHistory::Space{});
    ChartPeriod::Navigator nav;
    const time_t january = static_cast<time_t>(kNov1Local) + static_cast<time_t>(70) * 86400;
    uint32_t first = 0;
    TEST_ASSERT_TRUE(LongChartLoad::navigator(LongChartLoad::Range::Year, rig.history, january, nav, first));
    // Jan 9, 2027: the 12 months from Jan 10, 2026 hold Nov 1.
    TEST_ASSERT_EQUAL_INT32(0, nav.oldest);
    TEST_ASSERT_EQUAL_INT32(0, nav.latest);
    // The 12 months ending Dec 31, 2026 are Jan 1 - Dec 31.
    const time_t dec31 = static_cast<time_t>(kNov1Local) + static_cast<time_t>(60 * 24 + 1) * kH + 8 * kH;
    LongChartSeries::Layout year;
    TEST_ASSERT_TRUE(LongChartLoad::layout(LongChartLoad::Range::Year, 0, first, dec31, year));
    const LongHistory::ChartCaller callers[] = {LongHistory::ChartCaller::MainLoop, LongHistory::ChartCaller::Web};
    for (LongHistory::ChartCaller caller : callers) {
        LongChartLoad::Chart chart;
        TEST_ASSERT_EQUAL(static_cast<int>(LongChartLoad::Status::Ready),
                          static_cast<int>(LongChartLoad::load(LongChartLoad::Range::Year, rig.history, caller, year,
                                                               LongChartLoad::Metric{TEMP, false, 0}, chart)));
        TEST_ASSERT_EQUAL_UINT32(86400, chart.line_grid.slot_seconds);
        TEST_ASSERT_EQUAL_UINT32(365, chart.line.size());
        TEST_ASSERT_EQUAL_UINT32(365, chart.band.size());
        // Nov 1 is day 305 of 2026 (slot 304); Nov 3 is the day in progress.
        for (uint32_t day = 0; day < 3; ++day) {
            TEST_ASSERT_TRUE(chart.line[304 + day].valid);
            TEST_ASSERT_EQUAL_FLOAT(static_cast<float>(day + 1), chart.line[304 + day].mean);
            TEST_ASSERT_EQUAL_FLOAT(static_cast<float>(day + 1), chart.band[304 + day].low);
        }
        TEST_ASSERT_FALSE(chart.line[303].valid);
        TEST_ASSERT_FALSE(chart.line[307].valid);
    }
}

void test_weekly_chart_reaches_the_present_at_every_level() {
    writeQuarters(kNov8, kNov10 + 6 * kH);
    Rig rig;
    rig.history.poll(static_cast<time_t>(kNov10 + 6 * kH), true, LongHistory::Space{});
    constexpr uint32_t kWeek = 7 * 24 * kH;
    constexpr uint32_t kWeekOfNov2 = kNov9 - kWeek; // ladder weeks start on Monday 00:00 UTC
    constexpr uint32_t kFarFuture = kNov10 + 100 * kWeek;
    // w1: the closed week of Nov 2 (only Nov 8 has data) and the open week of Nov 9.
    g_chart.clear();
    TEST_ASSERT_EQUAL(static_cast<int>(LongHistory::ChartRead::Read),
                      static_cast<int>(rig.history.weeklyChart(LongHistory::ChartCaller::MainLoop, 1,
                                                               WeeklySummary::kAnchorEpoch, kFarFuture,
                                                               &collectChart, nullptr)));
    TEST_ASSERT_EQUAL_UINT32(2, g_chart.size());
    TEST_ASSERT_EQUAL_UINT32(kWeekOfNov2, g_chart[0].start_epoch);
    TEST_ASSERT_EQUAL_UINT32(24 * 12, g_chart[0].metrics[TEMP].count);
    TEST_ASSERT_EQUAL_UINT32(kNov9, g_chart[1].start_epoch);
    // w4 has no file yet: the one-week records stand in for it, each once.
    g_chart.clear();
    TEST_ASSERT_EQUAL(static_cast<int>(LongHistory::ChartRead::Read),
                      static_cast<int>(rig.history.weeklyChart(LongHistory::ChartCaller::MainLoop, 4,
                                                               WeeklySummary::kAnchorEpoch, kFarFuture,
                                                               &collectChart, nullptr)));
    TEST_ASSERT_EQUAL_UINT32(2, g_chart.size());
    TEST_ASSERT_EQUAL_UINT32(kWeekOfNov2, g_chart[0].start_epoch);
    TEST_ASSERT_EQUAL_UINT32(kNov9, g_chart[1].start_epoch);
    // Not a ladder level.
    TEST_ASSERT_EQUAL(static_cast<int>(LongHistory::ChartRead::Failed),
                      static_cast<int>(rig.history.weeklyChart(LongHistory::ChartCaller::MainLoop, 3,
                                                               WeeklySummary::kAnchorEpoch, kFarFuture,
                                                               &collectChart, nullptr)));
    uint32_t first = 0;
    TEST_ASSERT_TRUE(rig.history.firstRecordStart(first));
    TEST_ASSERT_EQUAL_UINT32(kNov8 - 24 * kH + 5 * kH, first); // Nov 7, 00:00 EST
}

// The Lifetime view as the device and the web dashboard load it: one period,
// from the oldest record to now, read from the week ladder.
void test_lifetime_reads_the_week_ladder_from_the_first_record() {
    writeQuarters(kNov8, kNov10 + 6 * kH);
    Rig rig;
    const time_t now = static_cast<time_t>(kNov10 + 6 * kH);
    rig.history.poll(now, true, LongHistory::Space{});
    ChartPeriod::Navigator nav;
    uint32_t first = 0;
    TEST_ASSERT_TRUE(LongChartLoad::navigator(LongChartLoad::Range::Lifetime, rig.history, now, nav, first));
    TEST_ASSERT_FALSE(LongChartLoad::hasPeriods(LongChartLoad::Range::Lifetime));
    TEST_ASSERT_EQUAL_INT32(0, nav.oldest);
    TEST_ASSERT_EQUAL_INT32(0, nav.latest);
    TEST_ASSERT_EQUAL_UINT32(kNov8 - 24 * kH + 5 * kH, first); // Nov 7, 00:00 EST
    LongChartSeries::Layout layout;
    TEST_ASSERT_TRUE(LongChartLoad::layout(LongChartLoad::Range::Lifetime, 0, first, now, layout));
    TEST_ASSERT_EQUAL_UINT32(1, layout.band_weeks);
    const LongHistory::ChartCaller callers[] = {LongHistory::ChartCaller::MainLoop, LongHistory::ChartCaller::Web};
    for (LongHistory::ChartCaller caller : callers) {
        LongChartLoad::Chart chart;
        TEST_ASSERT_EQUAL(static_cast<int>(LongChartLoad::Status::Ready),
                          static_cast<int>(LongChartLoad::load(LongChartLoad::Range::Lifetime, rig.history, caller,
                                                               layout, LongChartLoad::Metric{TEMP, false, 0},
                                                               chart)));
        TEST_ASSERT_EQUAL_UINT32(layout.band_slot_seconds, chart.band_grid.slot_seconds);
        TEST_ASSERT_FALSE(chart.band.empty());
        // The week in progress is on the chart: the records reach the present.
        TEST_ASSERT_TRUE(chart.band.back().valid);
    }
}

void test_chart_reads_refused_when_off() {
    Rig rig;
    rig.history.setEnabled(false);
    TEST_ASSERT_EQUAL(static_cast<int>(LongHistory::ChartRead::Off),
                      static_cast<int>(rig.history.hourlyChart(
                          LongHistory::ChartCaller::MainLoop, kNov9, kNov10, &collectChart, nullptr)));
    TEST_ASSERT_EQUAL(static_cast<int>(LongHistory::ChartRead::Off),
                      static_cast<int>(rig.history.dailyChart(
                          LongHistory::ChartCaller::MainLoop, kNov9, kNov10, &collectChart, nullptr)));
    TEST_ASSERT_EQUAL(static_cast<int>(LongHistory::ChartRead::Off),
                      static_cast<int>(rig.history.weeklyChart(
                          LongHistory::ChartCaller::MainLoop, 1, kNov9, kNov10, &collectChart, nullptr)));
}

// The history log is on but no card is ready: the chart reads say so
// instead of reporting a failed read.
void test_chart_reads_without_a_card_say_no_card() {
    SdCardManager missing; // never mounted
    ChartsHistory charts;
    LongHistory history{missing};
    TEST_ASSERT_TRUE(history.attach(charts));
    history.setEnabled(true);
    TEST_ASSERT_EQUAL(static_cast<int>(LongHistory::ChartRead::NoCard),
                      static_cast<int>(history.hourlyChart(
                          LongHistory::ChartCaller::MainLoop, kNov9, kNov10, &collectChart, nullptr)));
    TEST_ASSERT_EQUAL(static_cast<int>(LongHistory::ChartRead::NoCard),
                      static_cast<int>(history.dailyChart(
                          LongHistory::ChartCaller::MainLoop, kNov9, kNov10, &collectChart, nullptr)));
    TEST_ASSERT_EQUAL(static_cast<int>(LongHistory::ChartRead::NoCard),
                      static_cast<int>(history.weeklyChart(
                          LongHistory::ChartCaller::MainLoop, 1, kNov9, kNov10, &collectChart, nullptr)));
}

// The Month chart passes on why it could not read: off and no card.
void test_month_load_reports_off_and_no_card() {
    LongChartSeries::Layout november;
    const time_t nov30 = static_cast<time_t>(kNov1Local) + static_cast<time_t>(29 * 24 + 1) * kH + 8 * kH;
    TEST_ASSERT_TRUE(LongChartLoad::layout(LongChartLoad::Range::Month, 0, 0, nov30, november));
    LongChartLoad::Chart chart;
    {
        Rig rig;
        rig.history.setEnabled(false);
        TEST_ASSERT_EQUAL(static_cast<int>(LongChartLoad::Status::HistoryOff),
                          static_cast<int>(LongChartLoad::load(LongChartLoad::Range::Month, rig.history,
                                                               LongHistory::ChartCaller::Web, november,
                                                               LongChartLoad::Metric{TEMP, false, 0}, chart)));
    }
    SdCardManager missing; // never mounted
    ChartsHistory charts;
    LongHistory history{missing};
    TEST_ASSERT_TRUE(history.attach(charts));
    history.setEnabled(true);
    TEST_ASSERT_EQUAL(static_cast<int>(LongChartLoad::Status::NoCard),
                      static_cast<int>(LongChartLoad::load(LongChartLoad::Range::Month, history,
                                                           LongHistory::ChartCaller::Web, november,
                                                           LongChartLoad::Metric{TEMP, false, 0}, chart)));
    TEST_ASSERT_TRUE(chart.line.empty()); // unchanged unless Ready
}

void test_operations_refused_when_off() {
    // Polled with a trusted clock first, so a refusal is Off and not NoTime.
    writeQuarters(kNov8, kNov10 + 6 * kH);
    Rig rig;
    const time_t now = static_cast<time_t>(kNov10 + 6 * kH);
    rig.history.poll(now, true, LongHistory::Space{});
    rig.history.setEnabled(false);
    LongHistory::OpResults r;
    TEST_ASSERT_EQUAL(static_cast<int>(LongHistory::OpStatus::Off), static_cast<int>(rig.history.clearToday(now, r)));
    TEST_ASSERT_TRUE(r.items.empty());
    TEST_ASSERT_EQUAL(static_cast<int>(LongHistory::OpStatus::Off), static_cast<int>(rig.history.clearFuture(now, r)));
    TEST_ASSERT_TRUE(r.items.empty());
}

void test_card_full_auto_delete_removes_the_oldest_month_only() {
    writeQuarters(kNov8 - 40U * 86400U, kNov8 - 38U * 86400U); // Sept 29 - 30
    writeQuarters(kNov8, kNov10 + 6 * kH);
    Rig rig;
    const time_t now = static_cast<time_t>(kNov10 + 6 * kH);
    rig.history.poll(now, true, LongHistory::Space{}); // prepares, rebuilds, measures the rate
    LongHistory::Space full;
    full.known = true;
    full.free_bytes = 10; // less than one day
    rig.history.poll(now, true, full);
    TEST_ASSERT_EQUAL(static_cast<int>(StorageHealth::Kind::Full), static_cast<int>(rig.history.health().kind));
    TEST_ASSERT_FALSE(g_root->exists("/aura/history/15min/2026/09"));
    TEST_ASSERT_TRUE(g_root->exists("/aura/history/15min/2026/11/2026-11-08.csv"));
    TEST_ASSERT_TRUE(g_root->exists(kHourly)); // summaries are never deleted
    // Still full at the next reading; only the current month is left and it
    // is never deleted, so recording stops.
    full.free_bytes = 11;
    rig.history.poll(now, true, full);
    TEST_ASSERT_EQUAL(static_cast<int>(StorageHealth::Kind::RecordingStopped),
                      static_cast<int>(rig.history.health().kind));
    TEST_ASSERT_TRUE(g_root->exists("/aura/history/15min/2026/11/2026-11-10.csv"));
    // Space again: recording resumes.
    LongHistory::Space room;
    room.known = true;
    room.free_bytes = 1ULL << 40;
    rig.history.poll(now, true, room);
    TEST_ASSERT_EQUAL(static_cast<int>(StorageHealth::Kind::Ok), static_cast<int>(rig.history.health().kind));
}

void test_card_full_stop_recording_deletes_nothing() {
    writeQuarters(kNov8 - 40U * 86400U, kNov8 - 38U * 86400U);
    writeQuarters(kNov8, kNov10 + 6 * kH);
    Rig rig;
    rig.history.setFullAction(StorageHealth::FullAction::StopRecording);
    const time_t now = static_cast<time_t>(kNov10 + 6 * kH);
    rig.history.poll(now, true, LongHistory::Space{});
    LongHistory::Space full;
    full.known = true;
    full.free_bytes = 10;
    rig.history.poll(now, true, full);
    TEST_ASSERT_EQUAL(static_cast<int>(StorageHealth::Kind::RecordingStopped),
                      static_cast<int>(rig.history.health().kind));
    TEST_ASSERT_TRUE(g_root->exists("/aura/history/15min/2026/09"));
}

void test_low_space_uses_the_measured_rate() {
    writeQuarters(kNov8, kNov10 + 6 * kH);
    Rig rig;
    const time_t now = static_cast<time_t>(kNov10 + 6 * kH);
    rig.history.poll(now, true, LongHistory::Space{});
    const std::string nov9 = g_root->read("/aura/history/15min/2026/11/2026-11-09.csv");
    LongHistory::Space space;
    space.known = true;
    space.free_bytes = static_cast<uint64_t>(nov9.size()) * 10U; // well under 30 days with summaries
    rig.history.poll(now, true, space);
    const StorageHealth::Status s = rig.history.health();
    TEST_ASSERT_EQUAL(static_cast<int>(StorageHealth::Kind::LowSpace), static_cast<int>(s.kind));
    TEST_ASSERT_TRUE(s.days_left >= 7 && s.days_left <= 10);
}

void test_clear_future_needs_a_trusted_clock_and_removes_only_the_future() {
    writeQuarters(kNov8, kNov10 + 6 * kH);
    writeQuarters(kNov10 + 400U * 86400U, kNov10 + 401U * 86400U); // clock once set ahead
    Rig rig;
    const time_t now = static_cast<time_t>(kNov10 + 6 * kH);
    LongHistory::OpResults r;
    rig.history.poll(now, false, LongHistory::Space{});
    TEST_ASSERT_EQUAL(static_cast<int>(LongHistory::OpStatus::NoTime), static_cast<int>(rig.history.clearFuture(now, r)));
    TEST_ASSERT_TRUE(g_root->exists("/aura/history/15min/2027"));
    rig.history.poll(now, true, LongHistory::Space{});
    TEST_ASSERT_EQUAL(static_cast<int>(LongHistory::OpStatus::Done), static_cast<int>(rig.history.clearFuture(now, r)));
    TEST_ASSERT_TRUE(r.ok());
    TEST_ASSERT_FALSE(g_root->exists("/aura/history/15min/2027/12"));
    TEST_ASSERT_EQUAL(24, static_cast<int>(quarters(rig.sd, kQ10).size()));
    TEST_ASSERT_EQUAL(96, static_cast<int>(quarters(rig.sd, kQ9).size()));
}

// When 15-minute rows cannot be written and more quarters pass than the
// logger can hold, the health names the lost quarters, and keeps naming them
// after writes work again.
void test_lost_rows_reach_the_health() {
    Rig rig;
    ChartsHistory::setNowEpochFn(&chartNow);
    StorageManager storage;
    storage.begin();
    rig.charts.load(storage);
    LongHistory::Space room;
    room.known = true;
    room.free_bytes = 1ULL << 40;
    const uint32_t start = kNov10 + 6 * kH;
    setMillis(static_cast<uint32_t>((start - kNov10) * 1000ULL));
    rig.history.poll(static_cast<time_t>(start), true, room);
    TEST_ASSERT_EQUAL(static_cast<int>(StorageHealth::Kind::Ok), static_cast<int>(rig.history.health().kind));

    g_root->write("/aura/history/15min/2026/11", "x"); // a file where the month directory goes
    const uint32_t quarters = QuarterHourLogger::kMaxWaitingRows + 2;
    feedCharts(rig.charts, storage, start, start + quarters * kQ + 300);
    const time_t later = static_cast<time_t>(start + quarters * kQ + 300);
    rig.history.poll(later, true, room);
    StorageHealth::Status h = rig.history.health();
    TEST_ASSERT_EQUAL(static_cast<int>(StorageHealth::Kind::RowsLost), static_cast<int>(h.kind));
    TEST_ASSERT_EQUAL_UINT32(start, h.lost_first_epoch);
    TEST_ASSERT_EQUAL_UINT32(start + kQ, h.lost_last_epoch);

    TEST_ASSERT_EQUAL(0, unlink((g_root->root() + "/aura/history/15min/2026/11").c_str()));
    setMillis(static_cast<uint32_t>((later - kNov10) * 1000ULL) + QuarterHourLogger::kRetryMs);
    rig.history.poll(later, true, room);
    h = rig.history.health();
    TEST_ASSERT_EQUAL(static_cast<int>(StorageHealth::Kind::RowsLost), static_cast<int>(h.kind));
    TEST_ASSERT_EQUAL_UINT32(start, h.lost_first_epoch);
    TEST_ASSERT_TRUE(g_root->exists(kQ10));

    rig.history.setEnabled(false);
    rig.history.setEnabled(true);
    rig.history.poll(later, true, room);
    TEST_ASSERT_EQUAL(static_cast<int>(StorageHealth::Kind::Ok), static_cast<int>(rig.history.health().kind));
    ChartsHistory::setNowEpochFn(nullptr);
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_first_day_is_the_earliest_local_day);
    RUN_TEST(test_clear_today_cuts_only_today_across_two_utc_files);
    RUN_TEST(test_operations_refused_when_off);
    RUN_TEST(test_hourly_chart_reads_the_range_and_the_hour_in_progress);
    RUN_TEST(test_daily_chart_reads_the_local_days_and_the_day_in_progress);
    RUN_TEST(test_month_line_reads_hourly_records_and_band_reads_daily_records);
    RUN_TEST(test_month_navigator_runs_from_the_first_record_to_now);
    RUN_TEST(test_month_lines_read_each_metric_from_one_read);
    RUN_TEST(test_year_lines_and_no_metric);
    RUN_TEST(test_month_window_starting_before_the_first_record);
    RUN_TEST(test_year_reads_one_point_per_day_from_the_daily_records);
    RUN_TEST(test_month_load_reports_off_and_no_card);
    RUN_TEST(test_weekly_chart_reaches_the_present_at_every_level);
    RUN_TEST(test_lifetime_reads_the_week_ladder_from_the_first_record);
    RUN_TEST(test_chart_reads_refused_when_off);
    RUN_TEST(test_chart_reads_without_a_card_say_no_card);
    RUN_TEST(test_card_full_auto_delete_removes_the_oldest_month_only);
    RUN_TEST(test_card_full_stop_recording_deletes_nothing);
    RUN_TEST(test_low_space_uses_the_measured_rate);
    RUN_TEST(test_clear_future_needs_a_trusted_clock_and_removes_only_the_future);
    RUN_TEST(test_lost_rows_reach_the_health);
    return UNITY_END();
}
