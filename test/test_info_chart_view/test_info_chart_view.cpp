// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include <unity.h>

#include "ArduinoMock.h"
#include "modules/StorageManager.h"
#include "ui/InfoChartView.h"

void setUp() {
    setMillis(0);
    StorageManager::resetTestPersistence();
    StorageManager::setTestForceSaveFailure(false);
}

void tearDown() {
    StorageManager::setTestForceSaveFailure(false);
}

// A sensor page as the device opens it: with or without a chart.
static constexpr bool kTemp = true;
static constexpr bool kVoc = true;
static constexpr bool kRh = true;
static constexpr bool kAh = false;  // AH, MR, DP: text only
static constexpr bool kPressureNoAltitude = false;

void test_text_is_shown_until_a_chart_is_picked() {
    const Config::StoredConfig fresh;
    TEST_ASSERT_FALSE(fresh.info_chart_view);
    TEST_ASSERT_FALSE(InfoChartView::shows(fresh.info_chart_view, kTemp));
    TEST_ASSERT_FALSE(InfoChartView::shows(fresh.info_chart_view, kAh));
}

void test_a_chart_picked_on_one_page_shows_on_every_page_with_a_chart() {
    bool saved = false;
    saved = InfoChartView::afterToggle(saved, kTemp);
    TEST_ASSERT_TRUE(saved);
    TEST_ASSERT_TRUE(InfoChartView::shows(saved, kTemp));
    TEST_ASSERT_TRUE(InfoChartView::shows(saved, kVoc));
    TEST_ASSERT_TRUE(InfoChartView::shows(saved, kRh));
}

void test_text_picked_on_one_page_shows_on_every_page() {
    bool saved = true;
    saved = InfoChartView::afterToggle(saved, kVoc);
    TEST_ASSERT_FALSE(saved);
    TEST_ASSERT_FALSE(InfoChartView::shows(saved, kTemp));
    TEST_ASSERT_FALSE(InfoChartView::shows(saved, kRh));
}

void test_a_page_with_no_chart_shows_text_and_keeps_the_pick() {
    bool saved = InfoChartView::afterToggle(false, kRh);  // chart picked on RH
    TEST_ASSERT_FALSE(InfoChartView::shows(saved, kAh));  // AH: text
    TEST_ASSERT_FALSE(InfoChartView::shows(saved, kPressureNoAltitude));
    TEST_ASSERT_TRUE(InfoChartView::afterToggle(saved, kAh));  // hidden button: no change
    TEST_ASSERT_TRUE(InfoChartView::shows(saved, kRh));  // back on RH: chart again
}

void test_the_pick_survives_a_restart() {
    StorageManager storage;
    storage.begin();
    TEST_ASSERT_FALSE(storage.config().info_chart_view);
    storage.config().info_chart_view = InfoChartView::afterToggle(storage.config().info_chart_view, kTemp);
    TEST_ASSERT_TRUE(storage.saveConfig(true));

    StorageManager::preserveTestPersistenceForNextBegin();
    StorageManager restarted;
    restarted.begin();
    TEST_ASSERT_TRUE(restarted.config().info_chart_view);
    TEST_ASSERT_TRUE(InfoChartView::shows(restarted.config().info_chart_view, kVoc));

    restarted.config().info_chart_view = InfoChartView::afterToggle(restarted.config().info_chart_view, kVoc);
    TEST_ASSERT_TRUE(restarted.saveConfig(true));
    StorageManager::preserveTestPersistenceForNextBegin();
    StorageManager again;
    again.begin();
    TEST_ASSERT_FALSE(again.config().info_chart_view);
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_text_is_shown_until_a_chart_is_picked);
    RUN_TEST(test_a_chart_picked_on_one_page_shows_on_every_page_with_a_chart);
    RUN_TEST(test_text_picked_on_one_page_shows_on_every_page);
    RUN_TEST(test_a_page_with_no_chart_shows_text_and_keeps_the_pick);
    RUN_TEST(test_the_pick_survives_a_restart);
    return UNITY_END();
}
