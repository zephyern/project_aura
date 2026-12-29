// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include <unity.h>

#include "core/InternalRam.h"

void setUp() {}
void tearDown() {}

void test_low_when_free_or_largest_is_under_its_line() {
    InternalRam::Snapshot s;
    s.free = InternalRam::kLowFreeBytes;
    s.largest = InternalRam::kLowLargestBytes;
    TEST_ASSERT_FALSE(InternalRam::low(s));
    s.free = InternalRam::kLowFreeBytes - 1;
    TEST_ASSERT_TRUE(InternalRam::low(s));
    s.free = 100000;
    s.largest = InternalRam::kLowLargestBytes - 1;
    TEST_ASSERT_TRUE(InternalRam::low(s));
}

void test_format_names_every_number() {
    InternalRam::Snapshot s;
    s.free = 61234;
    s.largest = 28672;
    s.min_free = 40120;
    s.psram_free = 6123456;
    char out[96];
    InternalRam::format(s, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("int free=61234 largest=28672 min=40120 psram free=6123456", out);
}

void test_format_cuts_cleanly_in_a_small_buffer() {
    InternalRam::Snapshot s;
    char out[10];
    TEST_ASSERT_EQUAL(9, InternalRam::format(s, out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("int free=", out);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_low_when_free_or_largest_is_under_its_line);
    RUN_TEST(test_format_names_every_number);
    RUN_TEST(test_format_cuts_cleanly_in_a_small_buffer);
    return UNITY_END();
}
