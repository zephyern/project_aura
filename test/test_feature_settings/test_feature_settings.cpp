// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

// The device's MORE page and the web page change the same stored settings:
// a switch flipped through FeatureSettings::set (what the MORE page calls)
// shows on the web page's GET, and a web POST shows in FeatureSettings::isOn
// (what the MORE page draws). The Month, Year and Lifetime ranges and the
// history log change together, and turning either on needs an SD card, on
// both paths. The log starts and stops at once (LongHistory::setEnabled);
// when it cannot, nothing is saved. The upstream daily history always runs
// beside it and is not switched.

#include <unity.h>
#include <ArduinoJson.h>
#include <cstring>

#include "ArduinoMock.h"
#include "SdTempRoot.h"
#include "modules/ChartsHistory.h"
#include "modules/DailyExtremaHistory.h"
#include "modules/FeatureSettings.h"
#include "modules/LongHistory.h"
#include "modules/SdCardManager.h"
#include "modules/StorageManager.h"
#include "modules/WeatherManager.h"
#include "web/FakeWebRequest.h"
#include "web/WebChartsSettingsHandlers.h"
#include "web/WebContext.h"
#include "web/WebDailyHistoryHandlers.h"
#include "web/WebWeatherHandlers.h"

namespace {

using FeatureSettings::Result;
using FeatureSettings::Switch;

constexpr Switch kAll[] = {Switch::HistoryLog, Switch::CardFullStop,  Switch::ChartBand, Switch::ChartMonth,
                           Switch::ChartYear,  Switch::ChartLifetime, Switch::ChartAxis, Switch::ChartFullScreen,
                           Switch::ChartDerived, Switch::Weather};
constexpr Switch kRanges[] = {Switch::ChartMonth, Switch::ChartYear, Switch::ChartLifetime};

bool isRange(Switch which) {
    return which == Switch::ChartMonth || which == Switch::ChartYear || which == Switch::ChartLifetime;
}

bool fakeGet(const char *, int &http_status, char *body, size_t cap, size_t &len, bool &truncated) {
    const char *reply = "{\"main\":{\"temp\":7.5},\"dt\":1794380400}";
    http_status = 200;
    len = strlen(reply) < cap ? strlen(reply) : cap - 1;
    memcpy(body, reply, len);
    body[len] = '\0';
    truncated = false;
    return true;
}

constexpr const char *kChartsOff =
    "{\"band_enabled\":false,\"month_enabled\":false,\"year_enabled\":false,\"lifetime_enabled\":false,"
    "\"multi_enabled\":false,\"axis_enabled\":false,\"fullscreen_enabled\":false,\"derived_enabled\":false}";
constexpr const char *kChartsMonth =
    "{\"band_enabled\":false,\"month_enabled\":true,\"year_enabled\":false,\"lifetime_enabled\":false,"
    "\"multi_enabled\":false,\"axis_enabled\":false,\"fullscreen_enabled\":false,\"derived_enabled\":false}";
constexpr const char *kChartsBand =
    "{\"band_enabled\":true,\"month_enabled\":false,\"year_enabled\":false,\"lifetime_enabled\":false,"
    "\"multi_enabled\":false,\"axis_enabled\":false,\"fullscreen_enabled\":false,\"derived_enabled\":false}";
constexpr const char *kLogOn = "{\"log_enabled\":true,\"full_action\":\"auto_delete\"}";
constexpr const char *kLogOff = "{\"log_enabled\":false,\"full_action\":\"auto_delete\"}";

void takeIntervals(const ChartsHistory::CompletedInterval &, void *) {}

// `card` = an SD card is in and mounted (a temporary host directory).
// `log_attach_fails` = the charts listener is already taken, so the long-term
// history cannot attach (LongHistory::attached() false). Started as main.cpp
// does, from the stored settings.
struct Harness {
    FakeWebRequest request;
    StorageManager storage;
    WeatherManager weather;
    SdTempRoot root;
    SdCardManager sd;
    LongHistory history{sd};
    ChartsHistory charts;
    DailyExtremaHistory daily;
    WebHandlerContext context;
    explicit Harness(bool card = true, bool log_attach_fails = false) {
        storage.begin();
        weather.setHttpGet(fakeGet);
        weather.configure(false, String(""), false, 0, 0);
        if (card) root.mount(sd);
        if (log_attach_fails) TEST_ASSERT_TRUE(charts.setIntervalListener(&takeIntervals, nullptr));
        // main.cpp setup(): the upstream daily history always starts; the
        // long-term one is attached and started when the log is saved on.
        daily.begin(sd, true);
        history.setFullAction(storage.config().history_full_action);
        if (history.attach(charts) && storage.config().history_log_enabled) {
            TEST_ASSERT_TRUE(history.setEnabled(true));
        }
        context.server = &request;
        context.storage = &storage;
        context.weather = &weather;
        context.sd_card = &sd;
        context.daily_extrema = &daily;
        context.long_history = &history;
    }
    // What the MORE page passes (UiController::feature_targets).
    FeatureSettings::Targets targets() {
        return FeatureSettings::Targets{storage, history, weather, history.cardReady()};
    }
    // The log runs exactly when `on`.
    void assertLogRuns(bool on) {
        TEST_ASSERT_EQUAL(on, history.enabled());
        TEST_ASSERT_EQUAL(on, get(WebDailyHistoryHandlers::handleSettingsGet)["log_running"].as<bool>());
    }
    ArduinoJson::JsonDocument get(void (*fn)(WebHandlerContext &)) {
        fn(context);
        TEST_ASSERT_EQUAL_MESSAGE(200, request.response_status, request.response.c_str());
        return request.json();
    }
    ArduinoJson::JsonDocument send(const char *body, void (*fn)(WebHandlerContext &, bool, const char *)) {
        request.args["plain"] = body;
        fn(context, false, "{\"busy\":true}");
        return request.json();
    }
    ArduinoJson::JsonDocument post(const char *body, void (*fn)(WebHandlerContext &, bool, const char *)) {
        ArduinoJson::JsonDocument doc = send(body, fn);
        TEST_ASSERT_EQUAL_MESSAGE(200, request.response_status, request.response.c_str());
        return doc;
    }
    // A refused POST: 409, the card message, and nothing saved.
    void postRefused(const char *body, void (*fn)(WebHandlerContext &, bool, const char *)) {
        const Config::StoredConfig before = storage.config();
        ArduinoJson::JsonDocument doc = send(body, fn);
        TEST_ASSERT_EQUAL_MESSAGE(409, request.response_status, request.response.c_str());
        TEST_ASSERT_FALSE(doc["success"].as<bool>());
        TEST_ASSERT_EQUAL_STRING("card_required", doc["error_code"].as<const char *>());
        TEST_ASSERT_EQUAL_STRING(FeatureSettings::kCardRequiredMessage, doc["error"].as<const char *>());
        assertUnchanged(before);
    }
    void assertUnchanged(const Config::StoredConfig &before) {
        const Config::StoredConfig &cfg = storage.config();
        TEST_ASSERT_EQUAL(before.history_log_enabled, cfg.history_log_enabled);
        TEST_ASSERT_EQUAL(static_cast<int>(before.history_full_action), static_cast<int>(cfg.history_full_action));
        for (const ChartsSettings::Field &field : ChartsSettings::kFields) {
            TEST_ASSERT_EQUAL_MESSAGE(before.charts.*field.member, cfg.charts.*field.member, field.key);
        }
    }
};

// What the web page shows for each switch, read from its own GET routes.
bool webShows(Harness &h, Switch which) {
    switch (which) {
        case Switch::HistoryLog:
            return h.get(WebDailyHistoryHandlers::handleSettingsGet)["log_enabled"].as<bool>();
        case Switch::CardFullStop:
            return strcmp(h.get(WebDailyHistoryHandlers::handleSettingsGet)["full_action"].as<const char *>(),
                          "stop_recording") == 0;
        case Switch::ChartBand: return h.get(WebChartsSettingsHandlers::handleGet)["band_enabled"].as<bool>();
        case Switch::ChartMonth: return h.get(WebChartsSettingsHandlers::handleGet)["month_enabled"].as<bool>();
        case Switch::ChartYear: return h.get(WebChartsSettingsHandlers::handleGet)["year_enabled"].as<bool>();
        case Switch::ChartLifetime:
            return h.get(WebChartsSettingsHandlers::handleGet)["lifetime_enabled"].as<bool>();
        case Switch::ChartAxis: return h.get(WebChartsSettingsHandlers::handleGet)["axis_enabled"].as<bool>();
        case Switch::ChartFullScreen:
            return h.get(WebChartsSettingsHandlers::handleGet)["fullscreen_enabled"].as<bool>();
        case Switch::ChartDerived:
            return h.get(WebChartsSettingsHandlers::handleGet)["derived_enabled"].as<bool>();
        case Switch::Weather: return h.get(WebWeatherHandlers::handleSettingsGet)["enabled"].as<bool>();
    }
    TEST_FAIL_MESSAGE("unknown switch");
    return false;
}

}  // namespace

void setUp() { StorageManager::resetTestPersistence(); }
void tearDown() {}

void test_every_switch_starts_off_on_both() {
    Harness h;
    for (Switch which : kAll) {
        TEST_ASSERT_FALSE(FeatureSettings::isOn(h.storage.config(), which));
        TEST_ASSERT_FALSE(webShows(h, which));
    }
}

void test_long_history_reports_the_card() {
    Harness with_card(true);
    TEST_ASSERT_TRUE(with_card.history.cardReady());
    Harness without_card(false);
    TEST_ASSERT_FALSE(without_card.history.cardReady());
}

// Each switch turns on itself only, except a range, which also turns on the log.
void test_device_switch_shows_on_the_web_page() {
    for (Switch which : kAll) {
        StorageManager::resetTestPersistence();
        Harness h;
        TEST_ASSERT_EQUAL(static_cast<int>(Result::Saved),
                          static_cast<int>(FeatureSettings::set(h.targets(), which, true)));
        for (Switch other : kAll) {
            const bool expected = other == which || (isRange(which) && other == Switch::HistoryLog);
            TEST_ASSERT_EQUAL(expected, webShows(h, other));
            TEST_ASSERT_EQUAL(expected, FeatureSettings::isOn(h.storage.config(), other));
        }
        TEST_ASSERT_EQUAL(static_cast<int>(Result::Saved),
                          static_cast<int>(FeatureSettings::set(h.targets(), which, false)));
        TEST_ASSERT_FALSE(webShows(h, which));
    }
}

void test_web_changes_show_on_the_device() {
    Harness h;
    h.post("{\"log_enabled\":true,\"full_action\":\"stop_recording\"}", WebDailyHistoryHandlers::handleSettingsPost);
    h.post("{\"band_enabled\":true,\"month_enabled\":false,\"year_enabled\":true,\"lifetime_enabled\":false,"
           "\"multi_enabled\":false,\"axis_enabled\":true,\"fullscreen_enabled\":true,\"derived_enabled\":true}",
           WebChartsSettingsHandlers::handlePost);
    h.post("{\"enabled\":true}", WebWeatherHandlers::handleSettingsPost);
    const Config::StoredConfig &cfg = h.storage.config();
    TEST_ASSERT_TRUE(FeatureSettings::isOn(cfg, Switch::HistoryLog));
    TEST_ASSERT_TRUE(FeatureSettings::isOn(cfg, Switch::CardFullStop));
    TEST_ASSERT_TRUE(FeatureSettings::isOn(cfg, Switch::ChartBand));
    TEST_ASSERT_FALSE(FeatureSettings::isOn(cfg, Switch::ChartMonth));
    TEST_ASSERT_TRUE(FeatureSettings::isOn(cfg, Switch::ChartYear));
    TEST_ASSERT_FALSE(FeatureSettings::isOn(cfg, Switch::ChartLifetime));
    TEST_ASSERT_TRUE(FeatureSettings::isOn(cfg, Switch::ChartAxis));
    TEST_ASSERT_TRUE(FeatureSettings::isOn(cfg, Switch::ChartFullScreen));
    TEST_ASSERT_TRUE(FeatureSettings::isOn(cfg, Switch::ChartDerived));
    TEST_ASSERT_TRUE(FeatureSettings::isOn(cfg, Switch::Weather));
}

void test_device_range_turns_the_log_on_and_keeps_the_card_full_action() {
    for (Switch range : kRanges) {
        StorageManager::resetTestPersistence();
        Harness h;
        h.post("{\"log_enabled\":false,\"full_action\":\"stop_recording\"}",
               WebDailyHistoryHandlers::handleSettingsPost);
        TEST_ASSERT_EQUAL(static_cast<int>(Result::Saved),
                          static_cast<int>(FeatureSettings::set(h.targets(), range, true)));
        ArduinoJson::JsonDocument doc = h.get(WebDailyHistoryHandlers::handleSettingsGet);
        TEST_ASSERT_TRUE(doc["log_enabled"].as<bool>());
        TEST_ASSERT_EQUAL_STRING("stop_recording", doc["full_action"].as<const char *>());
        // The log started at once.
        TEST_ASSERT_TRUE(doc["log_running"].as<bool>());
        TEST_ASSERT_FALSE(doc["log_failed"].as<bool>());
        h.assertLogRuns(true);
    }
}

void test_web_range_turns_the_log_on_and_answers_with_it() {
    Harness h;
    ArduinoJson::JsonDocument doc = h.post(kChartsMonth, WebChartsSettingsHandlers::handlePost);
    TEST_ASSERT_TRUE(doc["success"].as<bool>());
    TEST_ASSERT_TRUE(doc["month_enabled"].as<bool>());
    TEST_ASSERT_TRUE(doc["history"]["log_enabled"].as<bool>());
    TEST_ASSERT_TRUE(doc["history"]["log_running"].as<bool>());
    TEST_ASSERT_FALSE(doc["history"]["log_failed"].as<bool>());
    TEST_ASSERT_EQUAL_STRING("auto_delete", doc["history"]["full_action"].as<const char *>());
    TEST_ASSERT_TRUE(h.storage.config().history_log_enabled);
}

void test_web_band_alone_leaves_the_log_off() {
    Harness h;
    ArduinoJson::JsonDocument doc = h.post(kChartsBand, WebChartsSettingsHandlers::handlePost);
    TEST_ASSERT_TRUE(doc["band_enabled"].as<bool>());
    TEST_ASSERT_FALSE(doc["history"]["log_enabled"].as<bool>());
    TEST_ASSERT_FALSE(h.storage.config().history_log_enabled);
}

// Our pick (not Daniel's yet): the log off turns the ranges off, so a range is
// never on with nothing to draw from.
void test_log_off_turns_the_ranges_off_on_both() {
    {
        Harness h;
        h.post("{\"band_enabled\":true,\"month_enabled\":true,\"year_enabled\":true,\"lifetime_enabled\":true,"
               "\"multi_enabled\":true,\"axis_enabled\":false,\"fullscreen_enabled\":false,\"derived_enabled\":false}",
               WebChartsSettingsHandlers::handlePost);
        TEST_ASSERT_EQUAL(static_cast<int>(Result::Saved),
                          static_cast<int>(FeatureSettings::set(h.targets(), Switch::HistoryLog, false)));
        const ChartsSettings::Values &charts = h.storage.config().charts;
        TEST_ASSERT_FALSE(charts.month_enabled);
        TEST_ASSERT_FALSE(charts.year_enabled);
        TEST_ASSERT_FALSE(charts.lifetime_enabled);
        TEST_ASSERT_TRUE(charts.band_enabled);
        TEST_ASSERT_TRUE(charts.multi_enabled);
        TEST_ASSERT_FALSE(h.storage.config().history_log_enabled);
    }
    StorageManager::resetTestPersistence();
    {
        Harness h;
        h.post(kChartsMonth, WebChartsSettingsHandlers::handlePost);
        ArduinoJson::JsonDocument doc = h.post(kLogOff, WebDailyHistoryHandlers::handleSettingsPost);
        TEST_ASSERT_FALSE(doc["log_enabled"].as<bool>());
        TEST_ASSERT_FALSE(doc["charts"]["month_enabled"].as<bool>());
        TEST_ASSERT_FALSE(h.storage.config().charts.month_enabled);
    }
}

void test_no_card_device_refuses_the_log_and_each_range() {
    for (Switch which : {Switch::HistoryLog, Switch::ChartMonth, Switch::ChartYear, Switch::ChartLifetime}) {
        StorageManager::resetTestPersistence();
        Harness h(false);
        TEST_ASSERT_FALSE(h.targets().card_ready);
        const Config::StoredConfig before = h.storage.config();
        TEST_ASSERT_EQUAL(static_cast<int>(Result::CardRequired),
                          static_cast<int>(FeatureSettings::set(h.targets(), which, true)));
        h.assertUnchanged(before);
        TEST_ASSERT_FALSE(webShows(h, which));
    }
}

void test_no_card_web_refuses_the_log_and_each_range() {
    {
        Harness h(false);
        h.postRefused(kLogOn, WebDailyHistoryHandlers::handleSettingsPost);
    }
    const char *ranges[] = {
        kChartsMonth,
        "{\"band_enabled\":false,\"month_enabled\":false,\"year_enabled\":true,\"lifetime_enabled\":false,"
        "\"multi_enabled\":false,\"axis_enabled\":false,\"fullscreen_enabled\":false,\"derived_enabled\":false}",
        "{\"band_enabled\":false,\"month_enabled\":false,\"year_enabled\":false,\"lifetime_enabled\":true,"
        "\"multi_enabled\":false,\"axis_enabled\":false,\"fullscreen_enabled\":false,\"derived_enabled\":false}",
    };
    for (const char *body : ranges) {
        StorageManager::resetTestPersistence();
        Harness h(false);
        h.postRefused(body, WebChartsSettingsHandlers::handlePost);
    }
}

// Switches that don't need the card still work without one, and so does
// turning things off.
void test_no_card_leaves_other_switches_and_turning_off_alone() {
    Harness h(false);
    h.post(kChartsBand, WebChartsSettingsHandlers::handlePost);
    TEST_ASSERT_EQUAL(static_cast<int>(Result::Saved),
                      static_cast<int>(FeatureSettings::set(h.targets(), Switch::CardFullStop, true)));
    TEST_ASSERT_EQUAL(static_cast<int>(Result::Saved),
                      static_cast<int>(FeatureSettings::set(h.targets(), Switch::Weather, true)));
    TEST_ASSERT_EQUAL(static_cast<int>(Result::Saved),
                      static_cast<int>(FeatureSettings::set(h.targets(), Switch::HistoryLog, false)));
    h.post(kChartsOff, WebChartsSettingsHandlers::handlePost);
    TEST_ASSERT_TRUE(FeatureSettings::isOn(h.storage.config(), Switch::CardFullStop));
    TEST_ASSERT_TRUE(FeatureSettings::isOn(h.storage.config(), Switch::Weather));
}

// A range already on stays saveable without a card: only turning one on
// needs the card.
void test_no_card_keeps_an_existing_range_saveable() {
    {
        Harness h(true);
        h.post(kChartsMonth, WebChartsSettingsHandlers::handlePost);
    }
    StorageManager::preserveTestPersistenceForNextBegin();
    Harness h(false);
    TEST_ASSERT_TRUE(h.storage.config().charts.month_enabled);
    h.post("{\"band_enabled\":true,\"month_enabled\":true,\"year_enabled\":false,\"lifetime_enabled\":false,"
           "\"multi_enabled\":false,\"axis_enabled\":false,\"fullscreen_enabled\":false,\"derived_enabled\":false}",
           WebChartsSettingsHandlers::handlePost);
    TEST_ASSERT_TRUE(h.storage.config().charts.band_enabled);
    TEST_ASSERT_EQUAL(static_cast<int>(Result::CardRequired),
                      static_cast<int>(FeatureSettings::set(h.targets(), Switch::ChartYear, true)));
}

void test_failed_save_changes_nothing_on_both() {
    Harness h;
    const Config::StoredConfig before = h.storage.config();
    StorageManager::setTestForceSaveFailure(true);
    TEST_ASSERT_EQUAL(static_cast<int>(Result::SaveFailed),
                      static_cast<int>(FeatureSettings::set(h.targets(), Switch::ChartMonth, true)));
    h.send(kChartsMonth, WebChartsSettingsHandlers::handlePost);
    TEST_ASSERT_EQUAL(500, h.request.response_status);
    TEST_ASSERT_EQUAL_STRING("Failed to save chart settings", h.request.json()["error"].as<const char *>());
    StorageManager::setTestForceSaveFailure(false);
    h.assertUnchanged(before);
}

void test_device_weather_switch_keeps_the_key_and_place_and_reconfigures() {
    Harness h;
    h.post("{\"enabled\":false,\"api_key\":\"abc123\",\"location\":{\"lat\":39.7392,\"lon\":-104.9903,"
           "\"label\":\"Denver, Colorado, US\"}}",
           WebWeatherHandlers::handleSettingsPost);
    TEST_ASSERT_EQUAL_STRING("off", h.get(WebWeatherHandlers::handleSettingsGet)["status"].as<const char *>());
    TEST_ASSERT_EQUAL(static_cast<int>(Result::Saved),
                      static_cast<int>(FeatureSettings::set(h.targets(), Switch::Weather, true)));
    ArduinoJson::JsonDocument doc = h.get(WebWeatherHandlers::handleSettingsGet);
    TEST_ASSERT_TRUE(doc["enabled"].as<bool>());
    TEST_ASSERT_TRUE(doc["key_saved"].as<bool>());
    TEST_ASSERT_EQUAL_STRING("Denver, Colorado, US", doc["place_label"].as<const char *>());
    // The manager was reconfigured at once: no longer "off".
    TEST_ASSERT_EQUAL_STRING("waiting", doc["status"].as<const char *>());
    TEST_ASSERT_EQUAL_STRING("abc123", h.storage.config().weather_api_key.c_str());
}

void test_device_chart_switch_keeps_the_multi_chart_setting() {
    Harness h;
    h.post("{\"band_enabled\":false,\"month_enabled\":false,\"year_enabled\":false,\"lifetime_enabled\":false,"
           "\"multi_enabled\":true,\"axis_enabled\":false,\"fullscreen_enabled\":false,\"derived_enabled\":false}",
           WebChartsSettingsHandlers::handlePost);
    TEST_ASSERT_EQUAL(static_cast<int>(Result::Saved),
                      static_cast<int>(FeatureSettings::set(h.targets(), Switch::ChartMonth, true)));
    ArduinoJson::JsonDocument doc = h.get(WebChartsSettingsHandlers::handleGet);
    TEST_ASSERT_TRUE(doc["multi_enabled"].as<bool>());
    TEST_ASSERT_TRUE(doc["month_enabled"].as<bool>());
}

void test_card_full_switch_keeps_the_log_switch_and_back() {
    Harness h;
    h.post(kLogOn, WebDailyHistoryHandlers::handleSettingsPost);
    TEST_ASSERT_EQUAL(static_cast<int>(Result::Saved),
                      static_cast<int>(FeatureSettings::set(h.targets(), Switch::CardFullStop, true)));
    ArduinoJson::JsonDocument doc = h.get(WebDailyHistoryHandlers::handleSettingsGet);
    TEST_ASSERT_TRUE(doc["log_enabled"].as<bool>());
    TEST_ASSERT_EQUAL_STRING("stop_recording", doc["full_action"].as<const char *>());
    TEST_ASSERT_EQUAL(static_cast<int>(Result::Saved),
                      static_cast<int>(FeatureSettings::set(h.targets(), Switch::CardFullStop, false)));
    TEST_ASSERT_EQUAL_STRING("auto_delete",
                             h.get(WebDailyHistoryHandlers::handleSettingsGet)["full_action"].as<const char *>());
}

// On, off, on again with no restart, from the device and from the web page.
void test_history_log_switches_live_on_both() {
    Harness h;
    h.assertLogRuns(false);
    TEST_ASSERT_EQUAL(static_cast<int>(Result::Saved),
                      static_cast<int>(FeatureSettings::set(h.targets(), Switch::HistoryLog, true)));
    h.assertLogRuns(true);
    TEST_ASSERT_EQUAL(static_cast<int>(Result::Saved),
                      static_cast<int>(FeatureSettings::set(h.targets(), Switch::HistoryLog, false)));
    h.assertLogRuns(false);
    ArduinoJson::JsonDocument doc = h.post(kLogOn, WebDailyHistoryHandlers::handleSettingsPost);
    TEST_ASSERT_TRUE(doc["log_running"].as<bool>());
    h.assertLogRuns(true);
    h.post(kLogOff, WebDailyHistoryHandlers::handleSettingsPost);
    h.assertLogRuns(false);
    // A range from the web page starts it too, and the log off stops it.
    h.post(kChartsMonth, WebChartsSettingsHandlers::handlePost);
    h.assertLogRuns(true);
    TEST_ASSERT_FALSE(h.get(WebDailyHistoryHandlers::handleSettingsGet)["log_failed"].as<bool>());
}

// Saved on at the last start: it runs from the start, no switch needed.
void test_history_log_saved_on_runs_from_the_start() {
    {
        Harness h;
        h.post(kLogOn, WebDailyHistoryHandlers::handleSettingsPost);
    }
    StorageManager::preserveTestPersistenceForNextBegin();
    Harness h;
    h.assertLogRuns(true);
}

// A clear running holds the history: the switch is refused, nothing saved,
// and both pages say why.
void test_busy_history_changes_nothing_on_both() {
    Harness h;
    h.history.setOperationRunningForTest(true);
    const Config::StoredConfig before = h.storage.config();
    TEST_ASSERT_EQUAL(static_cast<int>(Result::LogBusy),
                      static_cast<int>(FeatureSettings::set(h.targets(), Switch::HistoryLog, true)));
    h.assertUnchanged(before);
    TEST_ASSERT_EQUAL(static_cast<int>(Result::LogBusy),
                      static_cast<int>(FeatureSettings::set(h.targets(), Switch::ChartYear, true)));
    h.assertUnchanged(before);
    ArduinoJson::JsonDocument doc = h.send(kLogOn, WebDailyHistoryHandlers::handleSettingsPost);
    TEST_ASSERT_EQUAL(503, h.request.response_status);
    TEST_ASSERT_EQUAL_STRING(FeatureSettings::kLogBusyMessage, doc["error"].as<const char *>());
    h.send(kChartsMonth, WebChartsSettingsHandlers::handlePost);
    TEST_ASSERT_EQUAL(503, h.request.response_status);
    h.assertUnchanged(before);
    h.history.setOperationRunningForTest(false);
    h.assertLogRuns(false);
    // And the other way: running, then busy, then off refused.
    h.post(kLogOn, WebDailyHistoryHandlers::handleSettingsPost);
    h.history.setOperationRunningForTest(true);
    TEST_ASSERT_EQUAL(static_cast<int>(Result::LogBusy),
                      static_cast<int>(FeatureSettings::set(h.targets(), Switch::HistoryLog, false)));
    TEST_ASSERT_TRUE(h.storage.config().history_log_enabled);
    h.history.setOperationRunningForTest(false);
    h.assertLogRuns(true);
}

// The long-term history could not attach at start: turning the log on is
// refused with the reason, and a log saved on shows it failed.
void test_log_that_cannot_start_is_refused_and_shown() {
    {
        Harness h(true, true);
        const Config::StoredConfig before = h.storage.config();
        TEST_ASSERT_EQUAL(static_cast<int>(Result::LogUnavailable),
                          static_cast<int>(FeatureSettings::set(h.targets(), Switch::ChartMonth, true)));
        h.assertUnchanged(before);
        ArduinoJson::JsonDocument doc = h.send(kLogOn, WebDailyHistoryHandlers::handleSettingsPost);
        TEST_ASSERT_EQUAL(500, h.request.response_status);
        TEST_ASSERT_EQUAL_STRING(FeatureSettings::kLogUnavailableMessage, doc["error"].as<const char *>());
        h.assertUnchanged(before);
        h.assertLogRuns(false);
    }
    {
        Harness h;
        h.post(kLogOn, WebDailyHistoryHandlers::handleSettingsPost);
    }
    StorageManager::preserveTestPersistenceForNextBegin();
    Harness h(true, true);
    TEST_ASSERT_FALSE(h.history.enabled());
    ArduinoJson::JsonDocument doc = h.get(WebDailyHistoryHandlers::handleSettingsGet);
    TEST_ASSERT_TRUE(doc["log_enabled"].as<bool>());
    TEST_ASSERT_FALSE(doc["log_running"].as<bool>());
    TEST_ASSERT_TRUE(doc["log_failed"].as<bool>());
    // Other switches still save while the log stays as it is.
    TEST_ASSERT_EQUAL(static_cast<int>(Result::Saved),
                      static_cast<int>(FeatureSettings::set(h.targets(), Switch::ChartBand, true)));
    // Turning it off is saved (there is nothing to stop).
    TEST_ASSERT_EQUAL(static_cast<int>(Result::Saved),
                      static_cast<int>(FeatureSettings::set(h.targets(), Switch::HistoryLog, false)));
    TEST_ASSERT_FALSE(h.history.enabled());
    TEST_ASSERT_FALSE(h.get(WebDailyHistoryHandlers::handleSettingsGet)["log_failed"].as<bool>());
}

// Clear history on the web page clears only the upstream daily history, exactly
// as upstream, with the log on or off: the long-term log is never cleared by it
// (Daniel's decision), and a busy long-term history does not hold it up.
void test_web_clear_history_keeps_the_log() {
    Harness h;
    const char *upstream = DailyExtremaHistory::kDailyCsvPath;
    const char *quarter = "/aura/history/15min/2026/11/2026-11-08.csv";
    const char *hourly = "/aura/history/hourly/2026-11.csv";
    const char *days = "/aura/history/days/2026.csv";
    const char *weeks = "/aura/history/weeks/2026.csv";
    const char *ours[] = {quarter, hourly, days, weeks};
    const char *groups[] = {"/aura/history/15min", "/aura/history/hourly", "/aura/history/days",
                            "/aura/history/weeks"};
    auto checkKept = [&](const ArduinoJson::JsonDocument &reply) {
        TEST_ASSERT_TRUE(reply["success"].as<bool>());
        TEST_ASSERT_EQUAL(200, h.request.response_status);
        TEST_ASSERT_FALSE(h.root.exists(upstream));
        for (const char *path : ours) {
            TEST_ASSERT_TRUE(h.root.exists(path));
            TEST_ASSERT_EQUAL_STRING("kept", h.root.read(path).c_str());
        }
        bool listed_upstream = false;
        for (ArduinoJson::JsonObjectConst item : reply["files"].as<ArduinoJson::JsonArrayConst>()) {
            const String path = item["path"].as<const char *>();
            listed_upstream = listed_upstream || path == upstream;
            for (const char *group : groups) {
                TEST_ASSERT_FALSE_MESSAGE(path.rfind(group, 0) == 0, path.c_str());
            }
        }
        TEST_ASSERT_TRUE(listed_upstream);
    };
    auto writeAll = [&]() {
        h.root.write(upstream, "x");
        for (const char *path : ours) h.root.write(path, "kept");
    };

    h.post(kLogOn, WebDailyHistoryHandlers::handleSettingsPost);
    writeAll();
    checkKept(h.post("{}", WebDailyHistoryHandlers::handleClearHistory));

    writeAll();
    h.history.setOperationRunningForTest(true);
    checkKept(h.post("{}", WebDailyHistoryHandlers::handleClearHistory));
    h.history.setOperationRunningForTest(false);

    h.post(kLogOff, WebDailyHistoryHandlers::handleSettingsPost);
    writeAll();
    checkKept(h.post("{}", WebDailyHistoryHandlers::handleClearHistory));
}

void test_saved_switches_survive_a_restart() {
    {
        Harness h;
        TEST_ASSERT_EQUAL(static_cast<int>(Result::Saved),
                          static_cast<int>(FeatureSettings::set(h.targets(), Switch::ChartLifetime, true)));
    }
    StorageManager::preserveTestPersistenceForNextBegin();
    Harness h;
    TEST_ASSERT_TRUE(FeatureSettings::isOn(h.storage.config(), Switch::ChartLifetime));
    TEST_ASSERT_TRUE(FeatureSettings::isOn(h.storage.config(), Switch::HistoryLog));
    TEST_ASSERT_FALSE(FeatureSettings::isOn(h.storage.config(), Switch::Weather));
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_every_switch_starts_off_on_both);
    RUN_TEST(test_long_history_reports_the_card);
    RUN_TEST(test_device_switch_shows_on_the_web_page);
    RUN_TEST(test_web_changes_show_on_the_device);
    RUN_TEST(test_device_range_turns_the_log_on_and_keeps_the_card_full_action);
    RUN_TEST(test_web_range_turns_the_log_on_and_answers_with_it);
    RUN_TEST(test_web_band_alone_leaves_the_log_off);
    RUN_TEST(test_log_off_turns_the_ranges_off_on_both);
    RUN_TEST(test_no_card_device_refuses_the_log_and_each_range);
    RUN_TEST(test_no_card_web_refuses_the_log_and_each_range);
    RUN_TEST(test_no_card_leaves_other_switches_and_turning_off_alone);
    RUN_TEST(test_no_card_keeps_an_existing_range_saveable);
    RUN_TEST(test_failed_save_changes_nothing_on_both);
    RUN_TEST(test_device_weather_switch_keeps_the_key_and_place_and_reconfigures);
    RUN_TEST(test_device_chart_switch_keeps_the_multi_chart_setting);
    RUN_TEST(test_card_full_switch_keeps_the_log_switch_and_back);
    RUN_TEST(test_history_log_switches_live_on_both);
    RUN_TEST(test_history_log_saved_on_runs_from_the_start);
    RUN_TEST(test_busy_history_changes_nothing_on_both);
    RUN_TEST(test_log_that_cannot_start_is_refused_and_shown);
    RUN_TEST(test_web_clear_history_keeps_the_log);
    RUN_TEST(test_saved_switches_survive_a_restart);
    return UNITY_END();
}
