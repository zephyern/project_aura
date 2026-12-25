// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <Arduino.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>
#include <vector>

#ifndef UNIT_TEST
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#endif

#include "modules/ChartsHistory.h"
#include "modules/DailyHistoryStorage.h"
#include "modules/DailySummary.h"
#include "modules/HourlySummary.h"
#include "modules/QuarterHourLogger.h"
#include "modules/SummaryWriter.h"
#include "modules/WeeklySummary.h"

// The long-term history as one unit (docs/LONG_HISTORY.md): the 15-minute
// logger, the hourly, daily and weekly writers and the week ladder, plus the
// web operations on them (daily CSV download, today's CSV, clear all, clear
// today). The main loop calls attach/setEnabled/poll; the web task calls the
// rest. When the history log is on this replaces the upstream daily history.
class LongHistory {
public:
    explicit LongHistory(DailyHistoryStorage &storage);
    ~LongHistory();
    LongHistory(const LongHistory &) = delete;
    LongHistory &operator=(const LongHistory &) = delete;

    // False (logged) if the charts interval listener or a row listener is taken.
    bool attach(ChartsHistory &history);
    void setEnabled(bool enabled);
    bool enabled() const { return enabled_; }
    // Call once per loop pass after ChartsHistory::update.
    void poll(time_t now, bool time_trusted);

    // The daily CSV in the upstream daily.csv format, generated from the
    // daily records. Chunks go to `sink`; `bytes` is the total. Only records
    // ending at or before `end_limit` are included and `last_end` returns
    // the newest end included, so a second call with that limit produces
    // exactly the same text (records are only ever appended).
    using TextSink = bool (*)(const char *text, size_t len, void *context);
    enum class CsvResult : uint8_t { Ready, NoRecords, Failed };
    CsvResult dailyCsv(bool units_c, uint32_t end_limit, TextSink sink, void *context, size_t &bytes,
                       uint32_t &last_end) const;
    // Today's record so far (the daily writer's open bucket), same format with header.
    bool currentDayCsv(bool units_c, String &out) const;

    // Earliest local day ("YYYY-MM-DD") of any record; false when there is none.
    bool firstDay(char *out, size_t len) const;
    // Local day key and largest sample count of today's record so far.
    bool currentDay(uint32_t &day_key, uint32_t &sample_count) const;
    bool lastWriteOk() const;

private:
    class Lock {
    public:
        Lock(const LongHistory &owner, uint32_t timeout_ms);
        ~Lock();
        bool locked() const { return locked_; }

    private:
        const LongHistory &owner_;
        bool locked_;
    };
    static void intervalThunk(const ChartsHistory::CompletedInterval &interval, void *context);
    void setWritersEnabled(bool enabled);

    DailyHistoryStorage &storage_;
    QuarterHourLogger logger_;
    const HourlySummary::Level hourly_level_;
    const DailySummary::Level daily_level_;
    const WeeklySummary::Level weekly_level_;
    SummaryWriter hourly_;
    SummaryWriter daily_;
    SummaryWriter weekly_;
    uint32_t weekly_records_seen_ = UINT32_MAX; // forces one ladder update after preparation
    bool attached_ = false;
    bool enabled_ = false;
    bool op_running_ = false;
#ifndef UNIT_TEST
    mutable SemaphoreHandle_t mutex_ = nullptr;
#endif
};
