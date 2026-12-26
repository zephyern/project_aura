// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include <unity.h>

#include "ui/ChartHoldHint.h"

using ChartHoldHint::Action;
using ChartHoldHint::Hint;
using ChartHoldHint::kShowMs;

void setUp() {}
void tearDown() {}

static void assertAction(Action expected, Action actual) {
    TEST_ASSERT_EQUAL_INT(static_cast<int>(expected), static_cast<int>(actual));
}

void test_tap_shows_the_hint() {
    Hint hint;
    assertAction(Action::Show, hint.tap(true, 1000));
    TEST_ASSERT_TRUE(hint.shown());
}

void test_hint_hides_after_the_timeout() {
    Hint hint;
    hint.tap(true, 1000);
    assertAction(Action::None, hint.tick(true, 1000 + kShowMs - 1));
    TEST_ASSERT_TRUE(hint.shown());
    assertAction(Action::Hide, hint.tick(true, 1000 + kShowMs));
    TEST_ASSERT_FALSE(hint.shown());
    // Hidden once: later ticks do nothing.
    assertAction(Action::None, hint.tick(true, 1000 + kShowMs + 500));
}

void test_another_tap_restarts_the_timer() {
    Hint hint;
    hint.tap(true, 1000);
    assertAction(Action::Show, hint.tap(true, 3000));
    assertAction(Action::None, hint.tick(true, 1000 + kShowMs));
    assertAction(Action::Hide, hint.tick(true, 3000 + kShowMs));
}

void test_timeout_survives_millis_wraparound() {
    Hint hint;
    const uint32_t near_wrap = 0xFFFFFFFFu - 1000u;
    hint.tap(true, near_wrap);
    assertAction(Action::None, hint.tick(true, near_wrap + 1500u)); // wrapped past zero
    assertAction(Action::Hide, hint.tick(true, near_wrap + kShowMs));
}

void test_never_shows_with_the_switch_off() {
    Hint hint;
    assertAction(Action::None, hint.tap(false, 1000));
    TEST_ASSERT_FALSE(hint.shown());
    assertAction(Action::None, hint.tick(false, 1000 + kShowMs));
}

void test_switching_off_hides_a_shown_hint() {
    Hint hint;
    hint.tap(true, 1000);
    assertAction(Action::Hide, hint.tick(false, 1100));
    TEST_ASSERT_FALSE(hint.shown());
}

void test_tap_with_the_switch_off_hides_a_shown_hint() {
    Hint hint;
    hint.tap(true, 1000);
    assertAction(Action::Hide, hint.tap(false, 1100));
}

void test_hold_dismisses_the_hint() {
    Hint hint;
    hint.tap(true, 1000);
    assertAction(Action::Hide, hint.dismiss());
    assertAction(Action::None, hint.dismiss());
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_tap_shows_the_hint);
    RUN_TEST(test_hint_hides_after_the_timeout);
    RUN_TEST(test_another_tap_restarts_the_timer);
    RUN_TEST(test_timeout_survives_millis_wraparound);
    RUN_TEST(test_never_shows_with_the_switch_off);
    RUN_TEST(test_switching_off_hides_a_shown_hint);
    RUN_TEST(test_tap_with_the_switch_off_hides_a_shown_hint);
    RUN_TEST(test_hold_dismisses_the_hint);
    return UNITY_END();
}
