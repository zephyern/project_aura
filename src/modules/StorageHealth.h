// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stddef.h>
#include <stdint.h>

#include "modules/DailyHistoryStorage.h"

// The one storage-health verdict of the long-term history (pure), shown in
// the alert bar (docs/LONG_HISTORY.md, "Storage health").
namespace StorageHealth {

// Below this many days of space left at the measured rate, LowSpace.
constexpr uint32_t kLowSpaceDays = 30;
// Days measured for the rate (the most recent complete UTC days).
constexpr size_t kRateDays = 7;

// Setting `history.full_action` (docs/LONG_HISTORY.md, "Card full").
enum class FullAction : uint8_t { AutoDelete, StopRecording };
constexpr FullAction kDefaultFullAction = FullAction::AutoDelete;
// "auto_delete" / "stop_recording".
const char *fullActionName(FullAction action);
// False for any other text.
bool parseFullAction(const char *text, FullAction &out);

enum class Kind : uint8_t {
    Off,              // log off: nothing to show
    Ok,
    NoCard,           // log on, card missing or not mounted
    WriteError,       // last write failed (failure_kind)
    RecordingStopped, // card full and nothing left to delete, or full with StopRecording
    ClockBehind,      // a row was refused because the clock is behind the files
    Full,             // card full; AutoDelete is deleting the oldest detail
    LowSpace,         // fewer than kLowSpaceDays days left (days_left)
    RowsLost,         // 15-minute rows were lost to write errors (lost_first/last_epoch)
    OldFormat,        // a history file of an older format was refused (old_format_path)
};
// "off", "ok", "no_card", "write_error", "recording_stopped", "clock_behind",
// "full", "low_space", "rows_lost", "old_format" (the web status).
const char *kindName(Kind kind);
// True for the verdicts that mean history is not being saved or was lost
// (shown in red on the web page): NoCard, WriteError, RecordingStopped,
// ClockBehind, RowsLost, OldFormat.
bool isError(Kind kind);

struct Inputs {
    bool log_enabled = false;
    bool card_ready = false;
    bool write_error = false;
    DailyStorageFailureKind failure_kind = DailyStorageFailureKind::None;
    bool clock_behind = false;
    uint64_t free_bytes = 0;
    uint32_t bytes_per_day = 0; // 0: not measured yet (no complete day)
    FullAction full_action = FullAction::AutoDelete;
    bool nothing_left_to_delete = false; // AutoDelete found no whole month of 15-minute files
};

// Room for a long-term history file path (LongHistoryFiles::kPathCapacity).
constexpr size_t kPathCapacity = 48;

struct Status {
    Kind kind = Kind::Off;
    uint32_t days_left = 0;                                           // LowSpace only
    DailyStorageFailureKind failure_kind = DailyStorageFailureKind::None; // WriteError only
    uint32_t lost_first_epoch = 0; // RowsLost only: start of the earliest lost quarter
    uint32_t lost_last_epoch = 0;  // RowsLost only: start of the latest lost quarter
    char old_format_path[kPathCapacity] = {}; // OldFormat only: the refused file
};

// The card counts as full when less than one day's data fits, or when a
// write failed for lack of space.
Status evaluate(const Inputs &in);

// Rows lost since the log was switched on (first and last lost quarter
// starts; 0 = none): the verdict becomes RowsLost, which stays until the log
// is switched off, the history is cleared or the device restarts, so the loss
// is never missed. NoCard and RecordingStopped are shown instead while they
// last, since they say what to do now. Applied after evaluate() and after the
// card-full action, which acts on evaluate()'s verdict.
Status withLostRows(const Status &status, uint32_t lost_first_epoch, uint32_t lost_last_epoch);

// An older-format file was met (`path`; nullptr = none): the verdict becomes
// OldFormat naming it, since nothing more can be saved to or read from that
// file until it is moved off the card. It outranks every verdict but Off and
// NoCard, and stays until the log is switched off or the device restarts.
// Applied after withLostRows().
Status withOldFormat(const Status &status, const char *path);
// Days of data that fit in `free_bytes` at `bytes_per_day` (rounded down).
uint32_t daysLeft(uint64_t free_bytes, uint32_t bytes_per_day);

// Bytes the long-term history writes per day, measured on the card: the mean
// size of the given complete days' 15-minute files, plus the hourly and daily
// records those days produce at the measured size of each kind of record.
struct RateSample {
    const uint32_t *quarter_file_bytes = nullptr; // one per complete UTC day
    size_t days = 0;
    uint32_t hourly_record_bytes = 0; // mean length of an hourly record (0: none yet)
    uint32_t daily_record_bytes = 0;  // mean length of a daily record (0: none yet)
};
uint32_t bytesPerDay(const RateSample &sample);

} // namespace StorageHealth
