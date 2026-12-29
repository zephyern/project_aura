#include <unity.h>

#include <stdio.h>
#include <string.h>

#include "core/WifiJoinLog.h"

using namespace WifiJoinLog;

void setUp() {}
void tearDown() {}

namespace {
constexpr uint32_t kMin = 60UL * 1000UL;
constexpr uint32_t kRetryMs = 30000UL;
}

// Dec 29, 2026: the screen showed "reason=36 STA_LEAVING" every 30 s. That was
// Aura's own disconnect ending a failed attempt, not the router.
void test_leaving_right_after_own_disconnect_is_own() {
    TEST_ASSERT_TRUE(isOwnDisconnect(kReasonStaLeaving, true, 1000, 1000));
    TEST_ASSERT_TRUE(isOwnDisconnect(kReasonStaLeaving, true, 1000, 1000 + kOwnDisconnectWindowMs));
    TEST_ASSERT_TRUE(isOwnDisconnect(kReasonAssocLeave, true, 1000, 1200));
}

void test_leaving_without_recent_request_stays_a_warning() {
    TEST_ASSERT_FALSE(isOwnDisconnect(kReasonStaLeaving, false, 0, 1000));
    TEST_ASSERT_FALSE(isOwnDisconnect(kReasonStaLeaving, true, 1000, 1001 + kOwnDisconnectWindowMs));
}

void test_other_reasons_are_never_own() {
    TEST_ASSERT_FALSE(isOwnDisconnect(kReasonNoApFound, true, 1000, 1000));
    TEST_ASSERT_FALSE(isOwnDisconnect(kReasonAuthExpire, true, 1000, 1000));
    TEST_ASSERT_FALSE(isOwnDisconnect(kReasonBeaconTimeout, true, 1000, 1000));
}

void test_own_window_survives_millis_wrap() {
    TEST_ASSERT_TRUE(isOwnDisconnect(kReasonStaLeaving, true, 0xFFFFFF00UL, 0x00000100UL));
}

void test_tally_names_reasons_with_plain_hints_most_frequent_first() {
    ReasonTally tally;
    tally.add(kReasonNoApFound);
    tally.add(kReasonAuthExpire);
    tally.add(kReasonAuthExpire);
    char text[160];
    tally.format(text, sizeof(text));
    TEST_ASSERT_EQUAL_STRING("2x AUTH_EXPIRE (no answer to login), 1x NO_AP_FOUND (network not seen)", text);
    TEST_ASSERT_EQUAL_UINT16(3, tally.total());
}

void test_tally_unknown_reason_uses_number() {
    ReasonTally tally;
    tally.add(99);
    char text[64];
    tally.format(text, sizeof(text));
    TEST_ASSERT_EQUAL_STRING("1x reason 99", text);
}

void test_tally_empty_says_so() {
    ReasonTally tally;
    char text[64];
    tally.format(text, sizeof(text));
    TEST_ASSERT_EQUAL_STRING("no reason reported", text);
    TEST_ASSERT_TRUE(tally.empty());
}

void test_tally_overflow_counts_as_other() {
    ReasonTally tally;
    const uint32_t reasons[] = {2, 3, 4, 201, 202, 203, 204, 205};
    for (uint32_t r : reasons) tally.add(r);
    TEST_ASSERT_EQUAL_UINT16(8, tally.total());
    char text[400];
    tally.format(text, sizeof(text));
    TEST_ASSERT_NOT_NULL(strstr(text, ", 2x other"));
}

void test_tally_format_truncates_safely() {
    ReasonTally tally;
    tally.add(kReasonNoApFound, 40);
    tally.add(kReasonAuthExpire, 2);
    char text[20];
    const size_t n = tally.format(text, sizeof(text));
    TEST_ASSERT_EQUAL_size_t(strlen(text), n);
    TEST_ASSERT_TRUE(n < sizeof(text));
    TEST_ASSERT_EQUAL_STRING_LEN("40x NO_AP_FOUND", text, 15);
}

void test_tally_add_all_merges_counts() {
    ReasonTally a;
    ReasonTally b;
    a.add(kReasonNoApFound, 3);
    b.add(kReasonNoApFound, 2);
    b.add(kReasonAuthExpire);
    a.addAll(b);
    char text[160];
    a.format(text, sizeof(text));
    TEST_ASSERT_EQUAL_STRING("5x NO_AP_FOUND (network not seen), 1x AUTH_EXPIRE (no answer to login)", text);
}

// The every-30-s background retry: first few failures are warnings, then quiet
// with one summary warning every 10 minutes.
void test_streak_shows_first_failures_then_summaries() {
    JoinStreak streak;
    ReasonTally attempt;
    attempt.add(kReasonNoApFound);
    uint32_t now = 0;
    int warns = 0, summaries = 0, quiet = 0;
    for (int i = 0; i < 50; ++i) {  // 25 minutes of failures
        streak.noteAttemptFailed(now, attempt);
        switch (streak.showBackgroundFailure(now)) {
            case JoinStreak::Show::Warn: warns++; break;
            case JoinStreak::Show::Summary: summaries++; break;
            case JoinStreak::Show::Quiet: quiet++; break;
        }
        now += kRetryMs;
    }
    TEST_ASSERT_EQUAL_INT(JoinStreak::kDefaultLimits.shown_failures, warns);
    TEST_ASSERT_EQUAL_INT(2, summaries);
    TEST_ASSERT_EQUAL_INT(50 - 3 - 2, quiet);
    TEST_ASSERT_EQUAL_UINT16(50, streak.failedAttempts());
    TEST_ASSERT_EQUAL_UINT16(50, streak.reasons().total());
    TEST_ASSERT_TRUE(streak.shown());
}

void test_first_summary_comes_ten_minutes_after_last_warning() {
    JoinStreak streak;
    ReasonTally attempt;
    uint32_t now = 0;
    for (int i = 0; i < 3; ++i) {
        streak.noteAttemptFailed(now, attempt);
        TEST_ASSERT_EQUAL(JoinStreak::Show::Warn, streak.showBackgroundFailure(now));
        now += kRetryMs;
    }
    const uint32_t last_warn = now - kRetryMs;
    while (now - last_warn < 10 * kMin) {
        streak.noteAttemptFailed(now, attempt);
        TEST_ASSERT_EQUAL(JoinStreak::Show::Quiet, streak.showBackgroundFailure(now));
        now += kRetryMs;
    }
    streak.noteAttemptFailed(now, attempt);
    TEST_ASSERT_EQUAL(JoinStreak::Show::Summary, streak.showBackgroundFailure(now));
}

void test_join_reports_streak_and_clears_it() {
    JoinStreak streak;
    ReasonTally attempt;
    attempt.add(kReasonAuthExpire, 2);
    streak.noteAttemptFailed(1000, attempt);
    streak.noteAttemptFailed(31000, attempt);
    uint32_t failing_for = 0;
    TEST_ASSERT_EQUAL_UINT16(2, streak.noteJoined(61000, failing_for));
    TEST_ASSERT_EQUAL_UINT32(60000, failing_for);
    TEST_ASSERT_EQUAL_UINT16(0, streak.failedAttempts());
    TEST_ASSERT_TRUE(streak.reasons().empty());
    TEST_ASSERT_FALSE(streak.shown());
    TEST_ASSERT_EQUAL_UINT16(0, streak.noteJoined(70000, failing_for));
    TEST_ASSERT_EQUAL_UINT32(0, failing_for);
}

void test_new_streak_starts_with_warnings_again() {
    JoinStreak streak;
    ReasonTally attempt;
    uint32_t now = 0;
    for (int i = 0; i < 10; ++i) {
        streak.noteAttemptFailed(now, attempt);
        streak.showBackgroundFailure(now);
        now += kRetryMs;
    }
    uint32_t ignored = 0;
    streak.noteJoined(now, ignored);
    streak.noteAttemptFailed(now, attempt);
    TEST_ASSERT_EQUAL(JoinStreak::Show::Warn, streak.showBackgroundFailure(now));
}

void test_duration_words() {
    char text[24];
    formatDuration(35000, text, sizeof(text));
    TEST_ASSERT_EQUAL_STRING("35 s", text);
    formatDuration(4 * kMin + 10000, text, sizeof(text));
    TEST_ASSERT_EQUAL_STRING("4 min", text);
    formatDuration(65 * kMin, text, sizeof(text));
    TEST_ASSERT_EQUAL_STRING("1 h 5 min", text);
    formatDuration(120 * kMin, text, sizeof(text));
    TEST_ASSERT_EQUAL_STRING("2 h", text);
}

// The longest summary line must fit the System Log entry (192 bytes, see
// Logger::RecentEntry) so the reasons are not cut off.
void test_summary_line_fits_system_log_entry() {
    ReasonTally tally;
    tally.add(kReasonNoApFound, 9999);
    tally.add(kReasonAuthExpire, 999);
    char streak_text[112];
    tally.format(streak_text, sizeof(streak_text));
    char line[400];
    snprintf(line, sizeof(line),
             "still can't join Wi-Fi: %u failed tries over %s (%s); retrying every %u s",
             9999u, "23 h 59 min", streak_text, 30u);
    TEST_ASSERT_TRUE_MESSAGE(strlen(line) < 192, line);
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_leaving_right_after_own_disconnect_is_own);
    RUN_TEST(test_leaving_without_recent_request_stays_a_warning);
    RUN_TEST(test_other_reasons_are_never_own);
    RUN_TEST(test_own_window_survives_millis_wrap);
    RUN_TEST(test_tally_names_reasons_with_plain_hints_most_frequent_first);
    RUN_TEST(test_tally_unknown_reason_uses_number);
    RUN_TEST(test_tally_empty_says_so);
    RUN_TEST(test_tally_overflow_counts_as_other);
    RUN_TEST(test_tally_format_truncates_safely);
    RUN_TEST(test_tally_add_all_merges_counts);
    RUN_TEST(test_streak_shows_first_failures_then_summaries);
    RUN_TEST(test_first_summary_comes_ten_minutes_after_last_warning);
    RUN_TEST(test_join_reports_streak_and_clears_it);
    RUN_TEST(test_new_streak_starts_with_warnings_again);
    RUN_TEST(test_duration_words);
    RUN_TEST(test_summary_line_fits_system_log_entry);
    return UNITY_END();
}
