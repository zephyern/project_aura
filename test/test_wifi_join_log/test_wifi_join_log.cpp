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

void test_tally_without_hints_is_just_names() {
    ReasonTally tally;
    tally.add(kReasonAuthExpire, 2);
    tally.add(kReasonNoApFound, 1);
    char text[112];
    tally.format(text, sizeof(text), false);
    TEST_ASSERT_EQUAL_STRING("2x AUTH_EXPIRE, 1x NO_AP_FOUND", text);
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

namespace {
RamNow sampleRam() {
    RamNow ram;
    ram.internal_free = 41U * 1024U + 300U;
    ram.internal_largest = 18U * 1024U;
    ram.psram_free = 6U * 1024U * 1024U + 120U * 1024U;
    return ram;
}

// The worst case: every reason slot used with five-digit counts.
ReasonTally worstTally() {
    ReasonTally tally;
    tally.add(kReasonNoApFound, 9999);
    tally.add(kReasonAuthExpire, 9998);
    tally.add(kReasonAuthLeave, 9997);
    tally.add(kReasonInactivity, 9996);
    tally.add(kReasonHandshakeTimeout4Way, 9995);
    tally.add(kReasonBeaconTimeout, 9994);
    tally.add(99, 9993);
    return tally;
}

RamNow worstRam() {
    RamNow ram;
    ram.internal_free = 4000000000U;
    ram.internal_largest = 4000000000U;
    ram.psram_free = 4000000000U;
    ram.first_internal_free = 4000000000U;
    return ram;
}
}  // namespace

void test_ram_text_is_short_and_plain() {
    char text[80];
    formatRam(sampleRam(), text, sizeof(text));
    TEST_ASSERT_EQUAL_STRING("RAM int 41k free/18k largest, psram 6.1M", text);
    RamNow ram = sampleRam();
    ram.first_internal_free = 45U * 1024U;
    formatRam(ram, text, sizeof(text));
    TEST_ASSERT_EQUAL_STRING("RAM int 41k free/18k largest (45k at 1st fail), psram 6.1M", text);
    ram.internal_free = 900;
    ram.internal_largest = 512;
    ram.psram_free = 300U * 1024U;
    ram.first_internal_free = 0;
    formatRam(ram, text, sizeof(text));
    TEST_ASSERT_EQUAL_STRING("RAM int 900 free/512 largest, psram 300k", text);
}

void test_background_failure_names_reasons_and_memory() {
    ReasonTally tally;
    tally.add(kReasonNoApFound, 2);
    char line[kLineMax + 1];
    composeBackgroundFailure(line, sizeof(line), "connect transient failed early", tally, 4, 65000, 30, sampleRam());
    TEST_ASSERT_EQUAL_STRING("connect transient failed early: 2x NO_AP_FOUND (network not seen); 4 failed tries "
                             "over 1 min, retry in 30 s; RAM int 41k free/18k largest, psram 6.1M",
                             line);
}

void test_failure_without_reasons_has_no_empty_colon() {
    ReasonTally none;
    char line[kLineMax + 1];
    composeQuickFailure(line, sizeof(line), "connect failed", none, 2, 5, sampleRam());
    TEST_ASSERT_EQUAL_STRING("connect failed; retry 2/5; RAM int 41k free/18k largest, psram 6.1M", line);
}

void test_summary_names_reasons_and_memory_drift() {
    ReasonTally tally;
    tally.add(kReasonNoApFound, 24);
    tally.add(kReasonAuthExpire, 2);
    RamNow ram = sampleRam();
    ram.first_internal_free = 45U * 1024U;
    char line[kLineMax + 1];
    composeSummary(line, sizeof(line), 26, 12 * kMin, tally, 30, ram);
    // The plain-word hints do not fit beside the memory, so the line keeps
    // the reason names and drops the words in brackets rather than cutting
    // one in half.
    TEST_ASSERT_EQUAL_STRING("still can't join Wi-Fi: 26 failed tries over 12 min (24x NO_AP_FOUND, 2x "
                             "AUTH_EXPIRE); retrying every 30 s; RAM int 41k free/18k largest (45k at 1st fail), "
                             "psram 6.1M",
                             line);
}

void test_joined_line_has_memory() {
    RamNow ram = sampleRam();
    ram.first_internal_free = 45U * 1024U;
    char line[kLineMax + 1];
    composeJoined(line, sizeof(line), 31, 15 * kMin, "192.168.100.200", ram);
    TEST_ASSERT_EQUAL_STRING("connected after 31 failed tries over 15 min, IP: 192.168.100.200; RAM int 41k "
                             "free/18k largest (45k at 1st fail), psram 6.1M",
                             line);
}

// Every line must fit one System Log entry (192 bytes, Logger::RecentEntry)
// and, when something has to give, it is the reasons list, never the memory.
void test_worst_case_lines_fit_and_keep_memory() {
    const ReasonTally tally = worstTally();
    const RamNow ram = worstRam();
    char ram_text[96];
    formatRam(ram, ram_text, sizeof(ram_text));
    char line[400];
    size_t n = composeQuickFailure(line, sizeof(line), "hostname apply/verification failed", tally, 5, 5, ram);
    TEST_ASSERT_TRUE_MESSAGE(n <= kLineMax && strlen(line) == n, line);
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(line, ram_text), line);
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(line, "x NO_AP_FOUND"), line);

    n = composeBackgroundFailure(line, sizeof(line), "connect transient failed early", tally, 65535,
                                 0xFFFFFFFFUL, 30, ram);
    TEST_ASSERT_TRUE_MESSAGE(n <= kLineMax && strlen(line) == n, line);
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(line, ram_text), line);
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(line, "65535 failed tries"), line);

    n = composeSummary(line, sizeof(line), 65535, 0xFFFFFFFFUL, tally, 30, ram);
    TEST_ASSERT_TRUE_MESSAGE(n <= kLineMax && strlen(line) == n, line);
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(line, ram_text), line);
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(line, "retrying every 30 s"), line);

    n = composeJoined(line, sizeof(line), 65535, 0xFFFFFFFFUL, "255.255.255.255", ram);
    TEST_ASSERT_TRUE_MESSAGE(n <= kLineMax && strlen(line) == n, line);
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(line, ram_text), line);

    n = composeDriverError(line, sizeof(line), DriverCall::ScanStart, "ESP_ERR_WIFI_NOT_STARTED", ram);
    TEST_ASSERT_TRUE_MESSAGE(n <= kLineMax && strlen(line) == n, line);
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(line, ram_text), line);
}

void test_small_buffer_is_still_terminated() {
    char line[16];
    const size_t n = composeSummary(line, sizeof(line), 3, 1000, worstTally(), 30, sampleRam());
    TEST_ASSERT_EQUAL_size_t(strlen(line), n);
    TEST_ASSERT_TRUE(n < sizeof(line));
}

void test_driver_error_line_names_call_and_error() {
    char line[kLineMax + 1];
    composeDriverError(line, sizeof(line), DriverCall::Connect, "ESP_ERR_NO_MEM", sampleRam());
    TEST_ASSERT_EQUAL_STRING("esp_wifi_connect failed: ESP_ERR_NO_MEM; RAM int 41k free/18k largest, psram 6.1M",
                             line);
    composeDriverError(line, sizeof(line), DriverCall::Init, nullptr, sampleRam());
    TEST_ASSERT_EQUAL_STRING("esp_wifi_init failed: unknown error; RAM int 41k free/18k largest, psram 6.1M", line);
}

void test_driver_error_gate_warns_first_then_every_ten_minutes() {
    DriverErrorGate gate;
    const int32_t kNoMem = 0x101;
    const int32_t kState = 0x3007;
    TEST_ASSERT_TRUE(gate.shouldWarn(DriverCall::ScanStart, kNoMem, 1000));
    TEST_ASSERT_FALSE(gate.shouldWarn(DriverCall::ScanStart, kNoMem, 5000));
    TEST_ASSERT_FALSE(gate.shouldWarn(DriverCall::ScanStart, kNoMem, 1000 + 10 * kMin - 1));
    TEST_ASSERT_TRUE(gate.shouldWarn(DriverCall::ScanStart, kNoMem, 1000 + 10 * kMin));
    // A different error, or a different call, is news straight away.
    TEST_ASSERT_TRUE(gate.shouldWarn(DriverCall::ScanStart, kState, 1000 + 10 * kMin + 1));
    TEST_ASSERT_TRUE(gate.shouldWarn(DriverCall::Connect, kNoMem, 1000 + 10 * kMin + 2));
    // Survives millis() wrapping.
    DriverErrorGate wrap;
    TEST_ASSERT_TRUE(wrap.shouldWarn(DriverCall::Connect, kNoMem, 0xFFFFFF00UL));
    TEST_ASSERT_FALSE(wrap.shouldWarn(DriverCall::Connect, kNoMem, 0x00000100UL));
}

void test_streak_remembers_memory_at_first_failure() {
    JoinStreak streak;
    ReasonTally attempt;
    streak.noteAttemptFailed(0, attempt, 45000);
    streak.noteAttemptFailed(kRetryMs, attempt, 41000);
    TEST_ASSERT_EQUAL_UINT32(45000, streak.firstInternalFree());
    uint32_t ignored = 0;
    streak.noteJoined(2 * kRetryMs, ignored);
    TEST_ASSERT_EQUAL_UINT32(0, streak.firstInternalFree());
    streak.noteAttemptFailed(3 * kRetryMs, attempt, 39000);
    TEST_ASSERT_EQUAL_UINT32(39000, streak.firstInternalFree());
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
    RUN_TEST(test_tally_without_hints_is_just_names);
    RUN_TEST(test_tally_add_all_merges_counts);
    RUN_TEST(test_streak_shows_first_failures_then_summaries);
    RUN_TEST(test_first_summary_comes_ten_minutes_after_last_warning);
    RUN_TEST(test_join_reports_streak_and_clears_it);
    RUN_TEST(test_new_streak_starts_with_warnings_again);
    RUN_TEST(test_duration_words);
    RUN_TEST(test_ram_text_is_short_and_plain);
    RUN_TEST(test_background_failure_names_reasons_and_memory);
    RUN_TEST(test_failure_without_reasons_has_no_empty_colon);
    RUN_TEST(test_summary_names_reasons_and_memory_drift);
    RUN_TEST(test_joined_line_has_memory);
    RUN_TEST(test_worst_case_lines_fit_and_keep_memory);
    RUN_TEST(test_small_buffer_is_still_terminated);
    RUN_TEST(test_driver_error_line_names_call_and_error);
    RUN_TEST(test_driver_error_gate_warns_first_then_every_ten_minutes);
    RUN_TEST(test_streak_remembers_memory_at_first_failure);
    return UNITY_END();
}
