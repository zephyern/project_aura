// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include <unity.h>

#include "ui/ChartFullScreen.h"

using ChartFullScreen::Layout;
using ChartFullScreen::State;

void setUp() {}
void tearDown() {}

namespace {

constexpr int kTemp = 1;
constexpr int kCo2 = 2;

// The sensor pages' chart panel as screens.c makes it: 268 px high with the
// 174 px chart 66 px from its top; 409 px free under the 71 px top bar.
Layout screenLayout() {
    Layout normal;
    normal.panel = {142, 268};
    normal.chart = {66, 174};
    return normal;
}
constexpr int32_t kArea = 409;

}  // namespace

void test_arrow_only_with_the_switch_on_and_the_chart_shown() {
    TEST_ASSERT_FALSE(State::arrowShown(false, false));
    TEST_ASSERT_FALSE(State::arrowShown(false, true));  // switch off: pages exactly as before
    TEST_ASSERT_FALSE(State::arrowShown(true, false));  // text page
    TEST_ASSERT_TRUE(State::arrowShown(true, true));
}

void test_tap_opens_and_closes() {
    State state;
    TEST_ASSERT_FALSE(state.full());
    TEST_ASSERT_TRUE(state.tapArrow(true, true, kTemp));
    TEST_ASSERT_TRUE(state.sync(true, true, kTemp));  // redraws keep it
    TEST_ASSERT_FALSE(state.tapArrow(true, true, kTemp));
    TEST_ASSERT_FALSE(state.full());
}

void test_tap_without_an_arrow_does_nothing() {
    State state;
    TEST_ASSERT_FALSE(state.tapArrow(false, true, kTemp));
    TEST_ASSERT_FALSE(state.tapArrow(true, false, kTemp));
}

void test_changing_sensor_ends_it() {
    State state;
    state.tapArrow(true, true, kTemp);
    TEST_ASSERT_FALSE(state.sync(true, true, kCo2));
    TEST_ASSERT_FALSE(state.sync(true, true, kTemp));  // and it stays ended back on the first page
}

void test_text_or_switch_off_ends_it() {
    State text;
    text.tapArrow(true, true, kTemp);
    TEST_ASSERT_FALSE(text.sync(true, false, kTemp));
    TEST_ASSERT_FALSE(text.sync(true, true, kTemp));

    State off;
    off.tapArrow(true, true, kTemp);
    TEST_ASSERT_FALSE(off.sync(false, true, kTemp));
}

void test_leaving_the_page_ends_it() {
    State state;
    state.tapArrow(true, true, kTemp);
    state.leavePage();
    TEST_ASSERT_FALSE(state.full());
    TEST_ASSERT_FALSE(state.sync(true, true, kTemp));
}

void test_full_layout_grows_the_chart_into_the_area() {
    Layout full;
    TEST_ASSERT_TRUE(ChartFullScreen::fullLayout(screenLayout(), kArea, full));
    TEST_ASSERT_EQUAL_INT32(0, full.panel.y);
    TEST_ASSERT_EQUAL_INT32(409, full.panel.height);
    TEST_ASSERT_EQUAL_INT32(66, full.chart.y);           // range buttons stay above it
    TEST_ASSERT_EQUAL_INT32(409 - 66 - 28, full.chart.height);  // 28 px left for the time labels
}

void test_full_layout_refuses_what_cannot_grow() {
    Layout full;
    TEST_ASSERT_FALSE(ChartFullScreen::fullLayout(screenLayout(), 268, full));  // no taller than the panel
    Layout poking = screenLayout();
    poking.chart.height = 300;  // chart pokes out of its panel
    TEST_ASSERT_FALSE(ChartFullScreen::fullLayout(poking, kArea, full));
    Layout empty = screenLayout();
    empty.chart.height = 0;
    TEST_ASSERT_FALSE(ChartFullScreen::fullLayout(empty, kArea, full));
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_arrow_only_with_the_switch_on_and_the_chart_shown);
    RUN_TEST(test_tap_opens_and_closes);
    RUN_TEST(test_tap_without_an_arrow_does_nothing);
    RUN_TEST(test_changing_sensor_ends_it);
    RUN_TEST(test_text_or_switch_off_ends_it);
    RUN_TEST(test_leaving_the_page_ends_it);
    RUN_TEST(test_full_layout_grows_the_chart_into_the_area);
    RUN_TEST(test_full_layout_refuses_what_cannot_grow);
    return UNITY_END();
}
