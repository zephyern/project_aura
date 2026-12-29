#include <unity.h>

#include "core/InternetWatchdog.h"

namespace {
constexpr uint32_t kMin = 60UL * 1000UL;
constexpr InternetWatchdog::Limits kLimits{15 * kMin, 3};
}  // namespace

void setUp() {}
void tearDown() {}

// Dec 28, 2026: NTP and weather failed every 5 minutes while Wi-Fi stayed
// "connected". 15 minutes of only failures (3 or more) asks for one reconnect.
void test_recovers_after_a_window_of_only_failures() {
    InternetWatchdog dog(kLimits);
    dog.linkChanged(true, 0);
    dog.noteFailure(5 * kMin);
    dog.noteFailure(10 * kMin);
    dog.noteFailure(15 * kMin);
    TEST_ASSERT_TRUE(dog.poll(15 * kMin) == InternetWatchdog::Action::None);  // run began at 5 min
    TEST_ASSERT_TRUE(dog.poll(20 * kMin - 1) == InternetWatchdog::Action::None);
    TEST_ASSERT_TRUE(dog.poll(20 * kMin) == InternetWatchdog::Action::Recover);
    TEST_ASSERT_EQUAL_UINT16(1, dog.recoveries());
    // Answered once; the next poll starts a new window.
    TEST_ASSERT_TRUE(dog.poll(20 * kMin + 1) == InternetWatchdog::Action::None);
    TEST_ASSERT_EQUAL_UINT8(0, dog.failures());
}

void test_any_success_clears_the_run() {
    InternetWatchdog dog(kLimits);
    dog.linkChanged(true, 0);
    dog.noteFailure(1 * kMin);
    dog.noteFailure(6 * kMin);
    dog.noteSuccess(8 * kMin);
    dog.noteFailure(11 * kMin);
    dog.noteFailure(16 * kMin);
    TEST_ASSERT_TRUE(dog.poll(20 * kMin) == InternetWatchdog::Action::None);
    TEST_ASSERT_EQUAL_UINT32(9 * kMin, dog.failingForMs(20 * kMin));
}

void test_too_few_failures_never_recover() {
    InternetWatchdog dog(kLimits);
    dog.linkChanged(true, 0);
    dog.noteFailure(0);
    dog.noteFailure(1 * kMin);
    TEST_ASSERT_TRUE(dog.poll(60 * kMin) == InternetWatchdog::Action::None);
}

void test_no_traffic_means_no_action() {
    InternetWatchdog dog(kLimits);
    dog.linkChanged(true, 0);
    TEST_ASSERT_TRUE(dog.poll(120 * kMin) == InternetWatchdog::Action::None);
}

void test_failures_while_link_down_are_ignored() {
    InternetWatchdog dog(kLimits);
    dog.noteFailure(0);
    dog.noteFailure(5 * kMin);
    dog.noteFailure(10 * kMin);
    TEST_ASSERT_EQUAL_UINT8(0, dog.failures());
    TEST_ASSERT_TRUE(dog.poll(30 * kMin) == InternetWatchdog::Action::None);
}

void test_link_change_starts_over_but_keeps_recovery_count() {
    InternetWatchdog dog(kLimits);
    dog.linkChanged(true, 0);
    for (uint32_t t = 0; t <= 15 * kMin; t += 5 * kMin) dog.noteFailure(t);
    TEST_ASSERT_TRUE(dog.poll(15 * kMin) == InternetWatchdog::Action::Recover);
    // The reconnect we asked for drops and restores the link.
    dog.linkChanged(false, 15 * kMin);
    dog.linkChanged(true, 16 * kMin);
    TEST_ASSERT_EQUAL_UINT8(0, dog.failures());
    for (uint32_t t = 20 * kMin; t <= 35 * kMin; t += 5 * kMin) dog.noteFailure(t);
    TEST_ASSERT_TRUE(dog.poll(35 * kMin) == InternetWatchdog::Action::Recover);
    TEST_ASSERT_EQUAL_UINT16(2, dog.recoveries());
    dog.noteSuccess(40 * kMin);
    TEST_ASSERT_EQUAL_UINT16(0, dog.recoveries());
}

void test_millis_wraparound() {
    InternetWatchdog dog(kLimits);
    const uint32_t start = 0xFFFFFFFFUL - 2 * kMin;
    dog.linkChanged(true, start);
    dog.noteFailure(start);
    dog.noteFailure(start + 5 * kMin);
    dog.noteFailure(start + 10 * kMin);
    TEST_ASSERT_TRUE(dog.poll(start + 15 * kMin - 1) == InternetWatchdog::Action::None);
    TEST_ASSERT_TRUE(dog.poll(start + 15 * kMin) == InternetWatchdog::Action::Recover);
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_recovers_after_a_window_of_only_failures);
    RUN_TEST(test_any_success_clears_the_run);
    RUN_TEST(test_too_few_failures_never_recover);
    RUN_TEST(test_no_traffic_means_no_action);
    RUN_TEST(test_failures_while_link_down_are_ignored);
    RUN_TEST(test_link_change_starts_over_but_keeps_recovery_count);
    RUN_TEST(test_millis_wraparound);
    return UNITY_END();
}
