// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

// The version the screens show, for an official build and for branch builds
// (fork test firmware, scripts/set_build_id.py with AURA_BUILD_BRANCH). Each
// case compiles src/core/AppVersion.cpp with its own build defines.

#include <string.h>
#include <unity.h>

#include "core/AppVersion.h"

namespace official_7 {
#define APP_VERSION "1.2.1"
#define APP_BUILD_ID "5383b77-7-dual-i2c"
#define APP_HARDWARE_PROFILE "7_dual_i2c"
#include "../../src/core/AppVersion.cpp"
#undef APP_VERSION
#undef APP_BUILD_ID
#undef APP_HARDWARE_PROFILE
#undef APP_BRANCH_BUILD
} // namespace official_7

namespace main_7 {
#define APP_VERSION "1.2.1"
#define APP_BUILD_ID "main-5383b77-7-dual-i2c"
#define APP_HARDWARE_PROFILE "7_dual_i2c"
#define APP_BRANCH_BUILD 1
#include "../../src/core/AppVersion.cpp"
#undef APP_VERSION
#undef APP_BUILD_ID
#undef APP_HARDWARE_PROFILE
#undef APP_BRANCH_BUILD
} // namespace main_7

namespace branch_4_3 {
#define APP_VERSION "1.2.1"
#define APP_BUILD_ID "charts-value-axis-5383b77"
#define APP_HARDWARE_PROFILE "4_3"
#define APP_BRANCH_BUILD 1
#include "../../src/core/AppVersion.cpp"
#undef APP_VERSION
#undef APP_BUILD_ID
#undef APP_HARDWARE_PROFILE
#undef APP_BRANCH_BUILD
} // namespace branch_4_3

void setUp() {}
void tearDown() {}

static void test_official_build_shows_the_plain_version() {
    TEST_ASSERT_EQUAL_STRING("1.2.1 - 7-dual-i2c", official_7::AppVersion::displayVersion());
    TEST_ASSERT_EQUAL_STRING("1.2.1", official_7::AppVersion::fullVersion());
}

static void test_main_branch_build_shows_branch_and_commit() {
    TEST_ASSERT_EQUAL_STRING("1.2.1-main-5383b77-7-dual-i2c", main_7::AppVersion::displayVersion());
    TEST_ASSERT_EQUAL_STRING("1.2.1-main-5383b77-7-dual-i2c", main_7::AppVersion::fullVersion());
}

static void test_stack_branch_build_shows_branch_and_commit() {
    TEST_ASSERT_EQUAL_STRING("1.2.1-charts-value-axis-5383b77", branch_4_3::AppVersion::displayVersion());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_official_build_shows_the_plain_version);
    RUN_TEST(test_main_branch_build_shows_branch_and_commit);
    RUN_TEST(test_stack_branch_build_shows_branch_and_commit);
    return UNITY_END();
}
