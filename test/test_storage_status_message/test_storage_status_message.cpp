// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unity.h>

#include "ui/StorageStatusMessage.h"
#include "ui/UiStrings.h"

using StorageHealth::Kind;

namespace {

constexpr uint32_t kNov11 = 1794355200; // 2026-11-11T00:00:00Z = Nov 10, 19:00 in New York
constexpr uint32_t kQuarter = 900;
constexpr time_t kNow = kNov11 + 20 * 3600; // Nov 11, 15:00 in New York

// Lost quarters starting at first and last (UTC epochs).
StorageHealth::Status lost(uint32_t first, uint32_t last) {
    StorageHealth::Status s;
    s.kind = Kind::RowsLost;
    s.lost_first_epoch = first;
    s.lost_last_epoch = last;
    return s;
}

// The longest long-term history path: a 15-minute day file.
constexpr const char *kOldPath = "/aura/history/15min/2026/12/2026-12-27.csv";

StorageHealth::Status oldFormat() {
    StorageHealth::Status s;
    s.kind = Kind::OldFormat;
    snprintf(s.old_format_path, sizeof(s.old_format_path), "%s", kOldPath);
    return s;
}

StorageHealth::Status status(Kind kind, uint32_t days_left = 0) {
    StorageHealth::Status s;
    s.kind = kind;
    s.days_left = days_left;
    return s;
}

void assertText(Kind kind, const char *expected, uint32_t days_left = 0) {
    const StorageStatusMessage::Message m = StorageStatusMessage::build(status(kind, days_left), kNow);
    TEST_ASSERT_TRUE(m.shown);
    TEST_ASSERT_EQUAL(static_cast<int>(kind), static_cast<int>(m.kind));
    TEST_ASSERT_EQUAL_STRING(expected, m.text);
}

} // namespace

void setUp() {
    UiStrings::setLanguage(Config::Language::EN);
    setenv("TZ", "EST5EDT,M3.2.0,M11.1.0", 1);
    tzset();
}
void tearDown() {}

void test_off_and_ok_show_nothing() {
    TEST_ASSERT_FALSE(StorageStatusMessage::build(status(Kind::Off), kNow).shown);
    TEST_ASSERT_FALSE(StorageStatusMessage::build(status(Kind::Ok), kNow).shown);
}

void test_english_texts_are_the_decided_wording() {
    assertText(Kind::NoCard, "No SD card \xE2\x80\x93 history off");
    assertText(Kind::LowSpace, "SD card: about 12 days left", 12);
    assertText(Kind::Full, "SD card full \xE2\x80\x93 deleting oldest detail");
    assertText(Kind::RecordingStopped, "SD card full \xE2\x80\x93 recording stopped");
    assertText(Kind::ClockBehind, "Clock behind \xE2\x80\x93 recording paused");
    assertText(Kind::WriteError, "SD card error \xE2\x80\x93 history not saved");
    const StorageStatusMessage::Message old = StorageStatusMessage::build(oldFormat(), kNow);
    TEST_ASSERT_TRUE(old.shown);
    TEST_ASSERT_EQUAL_STRING("Old-format history file, not read: /aura/history/15min/2026/12/2026-12-27.csv",
                             old.text);
}

void test_every_language_has_every_text_and_fits() {
    const Kind kinds[] = {Kind::NoCard, Kind::LowSpace, Kind::Full, Kind::RecordingStopped,
                          Kind::ClockBehind, Kind::WriteError};
    for (int lang = 0; lang < static_cast<int>(Config::Language::COUNT); ++lang) {
        UiStrings::setLanguage(static_cast<Config::Language>(lang));
        for (Kind kind : kinds) {
            // The largest count a 32-bit days_left can print.
            const StorageStatusMessage::Message m = StorageStatusMessage::build(status(kind, UINT32_MAX), kNow);
            TEST_ASSERT_TRUE(m.shown);
            const size_t len = strlen(m.text);
            TEST_ASSERT_TRUE(len > 0);
            TEST_ASSERT_TRUE_MESSAGE(len < StorageStatusMessage::kTextCapacity - 1, m.text);
        }
        // The longest lost span: both ends on other days, so printed with dates.
        const StorageStatusMessage::Message gone =
            StorageStatusMessage::build(lost(kNov11 - 3 * 86400, kNov11 - 2 * 86400), kNow);
        TEST_ASSERT_TRUE(gone.shown);
        TEST_ASSERT_TRUE_MESSAGE(strlen(gone.text) < StorageStatusMessage::kTextCapacity - 1, gone.text);
        TEST_ASSERT_NULL_MESSAGE(strchr(gone.text, '%'), gone.text);
        TEST_ASSERT_NOT_NULL_MESSAGE(strstr(gone.text, "11-07 19:00"), gone.text);
        TEST_ASSERT_NOT_NULL_MESSAGE(strstr(gone.text, "11-08 19:15"), gone.text);
        // The older-format file is named in full in every language.
        const StorageStatusMessage::Message old = StorageStatusMessage::build(oldFormat(), kNow);
        TEST_ASSERT_TRUE(old.shown);
        TEST_ASSERT_TRUE_MESSAGE(strlen(old.text) < StorageStatusMessage::kTextCapacity - 1, old.text);
        TEST_ASSERT_NULL_MESSAGE(strchr(old.text, '%'), old.text);
        TEST_ASSERT_NOT_NULL_MESSAGE(strstr(old.text, kOldPath), old.text);
        const StorageStatusMessage::Message low = StorageStatusMessage::build(status(Kind::LowSpace, 7), kNow);
        TEST_ASSERT_NOT_NULL_MESSAGE(strstr(low.text, "7"), low.text);
        TEST_ASSERT_NULL_MESSAGE(strchr(low.text, '%'), low.text);
    }
}

// The lost span runs from the start of the earliest lost quarter to the end
// of the latest, in local time; today's times have no date.
void test_lost_rows_name_the_lost_span() {
    const uint32_t nine = kNov11 + 14 * 3600; // Nov 11, 09:00 in New York
    const StorageStatusMessage::Message today = StorageStatusMessage::build(lost(nine, nine + 3 * kQuarter), kNow);
    TEST_ASSERT_TRUE(today.shown);
    TEST_ASSERT_EQUAL(static_cast<int>(Kind::RowsLost), static_cast<int>(today.kind));
    TEST_ASSERT_EQUAL_STRING("SD card error \xE2\x80\x93 history 09:00\xE2\x80\x93" "10:00 lost", today.text);

    const StorageStatusMessage::Message one = StorageStatusMessage::build(lost(nine, nine), kNow);
    TEST_ASSERT_EQUAL_STRING("SD card error \xE2\x80\x93 history 09:00\xE2\x80\x93" "09:15 lost", one.text);

    // Two days later the same span carries its date.
    const StorageStatusMessage::Message later =
        StorageStatusMessage::build(lost(nine, nine + kQuarter), kNow + 2 * 86400);
    TEST_ASSERT_EQUAL_STRING("SD card error \xE2\x80\x93 history 11-11 09:00\xE2\x80\x93" "11-11 09:30 lost",
                             later.text);
}

// The web page shows the device's line in English whatever the device language.
void test_english_build_ignores_the_device_language() {
    UiStrings::setLanguage(Config::Language::DE);
    const StorageStatusMessage::Message device = StorageStatusMessage::build(status(Kind::WriteError), kNow);
    const StorageStatusMessage::Message web = StorageStatusMessage::buildEnglish(status(Kind::WriteError), kNow);
    TEST_ASSERT_EQUAL_STRING("SD-Fehler \xE2\x80\x93 Verlauf nicht gespeichert", device.text);
    TEST_ASSERT_EQUAL_STRING("SD card error \xE2\x80\x93 history not saved", web.text);
    const uint32_t nine = kNov11 + 14 * 3600;
    TEST_ASSERT_EQUAL_STRING("SD card error \xE2\x80\x93 history 09:00\xE2\x80\x93" "09:15 lost",
                             StorageStatusMessage::buildEnglish(lost(nine, nine), kNow).text);
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_off_and_ok_show_nothing);
    RUN_TEST(test_english_texts_are_the_decided_wording);
    RUN_TEST(test_every_language_has_every_text_and_fits);
    RUN_TEST(test_lost_rows_name_the_lost_span);
    RUN_TEST(test_english_build_ignores_the_device_language);
    return UNITY_END();
}
