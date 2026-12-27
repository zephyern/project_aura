// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include <unity.h>

#include "modules/StorageHealth.h"

using namespace StorageHealth;

namespace {

Inputs healthy() {
    Inputs in;
    in.log_enabled = true;
    in.card_ready = true;
    in.free_bytes = 1000ULL * 100000ULL; // 1000 days at 100 kB/day
    in.bytes_per_day = 100000;
    return in;
}

int kind(const Inputs &in) { return static_cast<int>(evaluate(in).kind); }

} // namespace

void setUp() {}
void tearDown() {}

void test_off_and_ok() {
    Inputs in = healthy();
    TEST_ASSERT_EQUAL(static_cast<int>(Kind::Ok), kind(in));
    in.log_enabled = false;
    in.card_ready = false;
    TEST_ASSERT_EQUAL(static_cast<int>(Kind::Off), kind(in));
}

void test_no_card() {
    Inputs in = healthy();
    in.card_ready = false;
    in.write_error = true;
    TEST_ASSERT_EQUAL(static_cast<int>(Kind::NoCard), kind(in));
}

void test_low_space_threshold_and_days() {
    Inputs in = healthy();
    in.free_bytes = 30ULL * 100000ULL;
    TEST_ASSERT_EQUAL(static_cast<int>(Kind::Ok), kind(in)); // exactly 30 days
    in.free_bytes -= 1;
    const Status s = evaluate(in);
    TEST_ASSERT_EQUAL(static_cast<int>(Kind::LowSpace), static_cast<int>(s.kind));
    TEST_ASSERT_EQUAL_UINT32(29, s.days_left);
}

void test_unmeasured_rate_is_never_low() {
    Inputs in = healthy();
    in.bytes_per_day = 0;
    in.free_bytes = 10;
    TEST_ASSERT_EQUAL(static_cast<int>(Kind::Ok), kind(in));
}

void test_full_by_space_and_by_no_space_error() {
    Inputs in = healthy();
    in.free_bytes = 99999;
    TEST_ASSERT_EQUAL(static_cast<int>(Kind::Full), kind(in));
    in = healthy();
    in.write_error = true;
    in.failure_kind = DailyStorageFailureKind::NoSpace;
    TEST_ASSERT_EQUAL(static_cast<int>(Kind::Full), kind(in));
}

void test_recording_stopped() {
    Inputs in = healthy();
    in.free_bytes = 10;
    in.full_action = FullAction::StopRecording;
    TEST_ASSERT_EQUAL(static_cast<int>(Kind::RecordingStopped), kind(in));
    in.full_action = FullAction::AutoDelete;
    in.nothing_left_to_delete = true;
    TEST_ASSERT_EQUAL(static_cast<int>(Kind::RecordingStopped), kind(in));
    in.free_bytes = healthy().free_bytes; // space again: not stopped
    TEST_ASSERT_EQUAL(static_cast<int>(Kind::Ok), kind(in));
}

void test_write_error_carries_kind_and_beats_clock_behind() {
    Inputs in = healthy();
    in.write_error = true;
    in.failure_kind = DailyStorageFailureKind::Io;
    in.clock_behind = true;
    const Status s = evaluate(in);
    TEST_ASSERT_EQUAL(static_cast<int>(Kind::WriteError), static_cast<int>(s.kind));
    TEST_ASSERT_EQUAL(static_cast<int>(DailyStorageFailureKind::Io), static_cast<int>(s.failure_kind));
    in.write_error = false;
    TEST_ASSERT_EQUAL(static_cast<int>(Kind::ClockBehind), kind(in));
}

void test_bytes_per_day_is_measured() {
    const uint32_t days[] = {90000, 100000, 110000};
    RateSample s;
    TEST_ASSERT_EQUAL_UINT32(0, bytesPerDay(s));
    s.quarter_file_bytes = days;
    s.days = 3;
    TEST_ASSERT_EQUAL_UINT32(100000, bytesPerDay(s));
    s.hourly_record_bytes = 1000;
    s.daily_record_bytes = 1100;
    TEST_ASSERT_EQUAL_UINT32(100000 + 24000 + 1100, bytesPerDay(s));
    TEST_ASSERT_EQUAL_UINT32(UINT32_MAX, daysLeft(5, 0));
    TEST_ASSERT_EQUAL_UINT32(2, daysLeft(250, 100));
}

// Lost rows outrank every verdict but no card and recording stopped, and
// carry the lost span; with none lost the verdict is unchanged.
void test_lost_rows_are_shown_until_cleared() {
    Status ok;
    ok.kind = Kind::Ok;
    TEST_ASSERT_EQUAL(static_cast<int>(Kind::Ok), static_cast<int>(withLostRows(ok, 0, 0).kind));
    const Status lost = withLostRows(ok, 1000, 1900);
    TEST_ASSERT_EQUAL(static_cast<int>(Kind::RowsLost), static_cast<int>(lost.kind));
    TEST_ASSERT_EQUAL_UINT32(1000, lost.lost_first_epoch);
    TEST_ASSERT_EQUAL_UINT32(1900, lost.lost_last_epoch);

    const Kind replaced[] = {Kind::Ok, Kind::WriteError, Kind::ClockBehind, Kind::Full, Kind::LowSpace};
    for (Kind k : replaced) {
        Status s;
        s.kind = k;
        TEST_ASSERT_EQUAL(static_cast<int>(Kind::RowsLost), static_cast<int>(withLostRows(s, 1000, 1000).kind));
    }
    const Kind kept[] = {Kind::Off, Kind::NoCard, Kind::RecordingStopped};
    for (Kind k : kept) {
        Status s;
        s.kind = k;
        TEST_ASSERT_EQUAL(static_cast<int>(k), static_cast<int>(withLostRows(s, 1000, 1000).kind));
    }
}

// An older-format file outranks every verdict but off and no card, names
// the file, and leaves the verdict unchanged when none was met.
void test_old_format_file_is_named() {
    const char *path = "/aura/history/15min/2026/12/2026-12-27.csv";
    Status ok;
    ok.kind = Kind::Ok;
    TEST_ASSERT_EQUAL(static_cast<int>(Kind::Ok), static_cast<int>(withOldFormat(ok, nullptr).kind));
    const Kind replaced[] = {Kind::Ok,   Kind::WriteError, Kind::ClockBehind,     Kind::Full,
                             Kind::LowSpace, Kind::RowsLost, Kind::RecordingStopped};
    for (Kind k : replaced) {
        Status s;
        s.kind = k;
        const Status old = withOldFormat(s, path);
        TEST_ASSERT_EQUAL(static_cast<int>(Kind::OldFormat), static_cast<int>(old.kind));
        TEST_ASSERT_EQUAL_STRING(path, old.old_format_path);
    }
    const Kind kept[] = {Kind::Off, Kind::NoCard};
    for (Kind k : kept) {
        Status s;
        s.kind = k;
        TEST_ASSERT_EQUAL(static_cast<int>(k), static_cast<int>(withOldFormat(s, path).kind));
    }
    TEST_ASSERT_EQUAL_STRING("old_format", kindName(Kind::OldFormat));
    TEST_ASSERT_TRUE(isError(Kind::OldFormat));
}

void test_kind_names_and_errors_for_the_web() {
    TEST_ASSERT_EQUAL_STRING("ok", kindName(Kind::Ok));
    TEST_ASSERT_EQUAL_STRING("write_error", kindName(Kind::WriteError));
    TEST_ASSERT_EQUAL_STRING("rows_lost", kindName(Kind::RowsLost));
    TEST_ASSERT_EQUAL_STRING("low_space", kindName(Kind::LowSpace));
    TEST_ASSERT_TRUE(isError(Kind::NoCard));
    TEST_ASSERT_TRUE(isError(Kind::WriteError));
    TEST_ASSERT_TRUE(isError(Kind::RecordingStopped));
    TEST_ASSERT_TRUE(isError(Kind::ClockBehind));
    TEST_ASSERT_TRUE(isError(Kind::RowsLost));
    TEST_ASSERT_FALSE(isError(Kind::Ok));
    TEST_ASSERT_FALSE(isError(Kind::Full));
    TEST_ASSERT_FALSE(isError(Kind::LowSpace));
    TEST_ASSERT_FALSE(isError(Kind::Off));
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_off_and_ok);
    RUN_TEST(test_no_card);
    RUN_TEST(test_low_space_threshold_and_days);
    RUN_TEST(test_unmeasured_rate_is_never_low);
    RUN_TEST(test_full_by_space_and_by_no_space_error);
    RUN_TEST(test_recording_stopped);
    RUN_TEST(test_write_error_carries_kind_and_beats_clock_behind);
    RUN_TEST(test_bytes_per_day_is_measured);
    RUN_TEST(test_lost_rows_are_shown_until_cleared);
    RUN_TEST(test_old_format_file_is_named);
    RUN_TEST(test_kind_names_and_errors_for_the_web);
    return UNITY_END();
}
