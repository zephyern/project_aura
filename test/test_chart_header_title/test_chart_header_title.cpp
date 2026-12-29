// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include <unity.h>

#include <string.h>

#include "ui/ChartHeaderTitle.h"

using ChartHeaderTitle::Form;
using ChartHeaderTitle::Text;

void setUp() {}
void tearDown() {}

namespace {

Form chosen(int32_t large, int32_t small, int32_t two, int32_t room, bool &found) {
    const int32_t widths[ChartHeaderTitle::kFormCount] = {large, small, two};
    Form form = Form::SmallTwoLines;
    found = ChartHeaderTitle::choose(widths, room, form);
    return form;
}

} // namespace

// The Dec 29 photo: "Nov 30 – Dec 29" is 162 px in the 18 px font and the
// old room between the arrows was 155 px, so it scrolled. Each form is
// tried in turn.
void test_choose_takes_the_first_form_that_fits() {
    bool found = false;
    TEST_ASSERT_EQUAL(Form::Large, chosen(162, 126, 84, 216, found));
    TEST_ASSERT_TRUE(found);
    TEST_ASSERT_EQUAL(Form::Small, chosen(162, 126, 84, 155, found));
    TEST_ASSERT_TRUE(found);
    TEST_ASSERT_EQUAL(Form::SmallTwoLines, chosen(162, 126, 84, 100, found));
    TEST_ASSERT_TRUE(found);
    // Exactly the room fits.
    TEST_ASSERT_EQUAL(Form::Large, chosen(162, 126, 84, 162, found));
    TEST_ASSERT_TRUE(found);
}

void test_choose_fails_when_nothing_fits() {
    bool found = true;
    chosen(162, 126, 84, 83, found);
    TEST_ASSERT_FALSE(found);
    chosen(162, 126, 84, 0, found);
    TEST_ASSERT_FALSE(found);
    chosen(162, 126, 84, -5, found);
    TEST_ASSERT_FALSE(found);
    // A form that measured nothing (no text) is never chosen.
    TEST_ASSERT_EQUAL(Form::Small, chosen(0, 126, 84, 200, found));
    TEST_ASSERT_TRUE(found);
}

void test_period_text_breaks_after_the_dash() {
    Text text;
    TEST_ASSERT_TRUE(ChartHeaderTitle::periodText("Nov 30", "Dec 29", text));
    TEST_ASSERT_EQUAL_STRING("Nov 30 \u2013 Dec 29", text.one_line);
    TEST_ASSERT_EQUAL_STRING("Nov 30 \u2013\nDec 29", text.two_lines);
    TEST_ASSERT_TRUE(ChartHeaderTitle::periodText("maalis 2025", "maalis 2026", text));
    TEST_ASSERT_EQUAL_STRING("maalis 2025 \u2013 maalis 2026", text.one_line);
    TEST_ASSERT_FALSE(ChartHeaderTitle::periodText("", "Dec 29", text));
    TEST_ASSERT_FALSE(ChartHeaderTitle::periodText("Nov 30", nullptr, text));
}

void test_full_text_names_sensor_range_and_period() {
    Text text;
    TEST_ASSERT_TRUE(ChartHeaderTitle::fullText("CO2", "Month", "Nov 30 \u2013 Dec 29", text));
    TEST_ASSERT_EQUAL_STRING("CO2 | Month | Nov 30 \u2013 Dec 29", text.one_line);
    TEST_ASSERT_EQUAL_STRING("CO2 | Month\nNov 30 \u2013 Dec 29", text.two_lines);
    TEST_ASSERT_TRUE(ChartHeaderTitle::fullText("CO2", "24h", nullptr, text));
    TEST_ASSERT_EQUAL_STRING("CO2 | 24h", text.one_line);
    TEST_ASSERT_EQUAL_STRING("CO2\n24h", text.two_lines);
    TEST_ASSERT_TRUE(ChartHeaderTitle::fullText("CO2", "All", "", text));
    TEST_ASSERT_EQUAL_STRING("CO2 | All", text.one_line);
    TEST_ASSERT_FALSE(ChartHeaderTitle::fullText("", "24h", nullptr, text));
    TEST_ASSERT_FALSE(ChartHeaderTitle::fullText("CO2", nullptr, nullptr, text));
}

void test_texts_refuse_what_does_not_fit() {
    char longer[ChartHeaderTitle::kTextCapacity + 1];
    memset(longer, 'x', sizeof(longer) - 1);
    longer[sizeof(longer) - 1] = '\0';
    Text text;
    TEST_ASSERT_FALSE(ChartHeaderTitle::plainText(longer, text));
    TEST_ASSERT_FALSE(ChartHeaderTitle::fullText(longer, "24h", nullptr, text));
    TEST_ASSERT_FALSE(ChartHeaderTitle::periodText(longer, "Dec 29", text));
    TEST_ASSERT_TRUE(ChartHeaderTitle::plainText("Month", text));
    TEST_ASSERT_EQUAL_STRING("Month", text.one_line);
    TEST_ASSERT_EQUAL_STRING("Month", text.two_lines);
    TEST_ASSERT_FALSE(ChartHeaderTitle::plainText("", text));
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_choose_takes_the_first_form_that_fits);
    RUN_TEST(test_choose_fails_when_nothing_fits);
    RUN_TEST(test_period_text_breaks_after_the_dash);
    RUN_TEST(test_full_text_names_sensor_range_and_period);
    RUN_TEST(test_texts_refuse_what_does_not_fit);
    return UNITY_END();
}
