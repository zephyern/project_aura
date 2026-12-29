// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include <unity.h>

#include <string.h>
#include <string>

#include "ui/DiagLogText.h"

void setUp() {}
void tearDown() {}

// The 10:17 PM photo's line, as WeatherTask writes it: it used to stop at
// "(clock set; connec...".
static const char kWeatherNoMemory[] =
    "weather check failed: no_memory (clock set; connected) open ESP_ERR_NO_MEM; tls ESP_ERR_MBEDTLS_SSL_SETUP_FAILED "
    "-0x7F00 flags 0x0; errno 0; int RAM 18432/7680; sock 6/16";

void test_a_long_reason_is_kept_whole() {
    static char text[DiagLogText::kTextCapacity];
    size_t used = 0;
    TEST_ASSERT_TRUE(DiagLogText::appendLine(text, sizeof(text), used, 'W', "Weather", kWeatherNoMemory));
    TEST_ASSERT_EQUAL_STRING((std::string("W Weather  ") + kWeatherNoMemory).c_str(), text);
}

void test_a_message_longer_than_the_logger_keeps_ends_in_dots() {
    char message[300];
    memset(message, 'x', sizeof(message) - 1);
    message[sizeof(message) - 1] = '\0';
    char out[DiagLogText::kMessageMaxChars + 1];
    DiagLogText::compactMessage(message, out, sizeof(out));
    TEST_ASSERT_EQUAL(DiagLogText::kMessageMaxChars, strlen(out));
    TEST_ASSERT_EQUAL_STRING("...", out + strlen(out) - 3);
}

void test_spaces_and_newlines_fold() {
    char out[64];
    DiagLogText::compactMessage("  a\tb\n\nc   d  ", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("a b c d", out);
}

void test_seventeen_full_lines_fit_and_the_eighteenth_is_refused_unchanged() {
    static char text[DiagLogText::kTextCapacity];
    char message[DiagLogText::kMessageMaxChars + 1];
    memset(message, 'm', DiagLogText::kMessageMaxChars);
    message[DiagLogText::kMessageMaxChars] = '\0';
    size_t used = 0;
    for (int i = 0; i < 17; ++i) {
        TEST_ASSERT_TRUE(DiagLogText::appendLine(text, sizeof(text), used, 'E', "Charts", message));
    }
    const size_t before = used;
    TEST_ASSERT_FALSE(DiagLogText::appendLine(text, sizeof(text), used, 'E', "Charts", message));
    TEST_ASSERT_EQUAL(before, used);
    TEST_ASSERT_EQUAL(before, strlen(text));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_a_long_reason_is_kept_whole);
    RUN_TEST(test_a_message_longer_than_the_logger_keeps_ends_in_dots);
    RUN_TEST(test_spaces_and_newlines_fold);
    RUN_TEST(test_seventeen_full_lines_fit_and_the_eighteenth_is_refused_unchanged);
    return UNITY_END();
}
