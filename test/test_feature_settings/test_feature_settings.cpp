// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

// The device's MORE page and the web page change the same stored settings:
// a switch flipped through FeatureSettings::set (what the MORE page calls)
// shows on the web page's GET, and a web POST shows in FeatureSettings::isOn
// (what the MORE page draws).

#include <unity.h>
#include <ArduinoJson.h>
#include <cstring>

#include "ArduinoMock.h"
#include "modules/FeatureSettings.h"
#include "modules/StorageManager.h"
#include "modules/WeatherManager.h"
#include "web/FakeWebRequest.h"
#include "web/WebChartsSettingsHandlers.h"
#include "web/WebContext.h"
#include "web/WebDailyHistoryHandlers.h"
#include "web/WebWeatherHandlers.h"

namespace {

using FeatureSettings::Switch;

constexpr Switch kAll[] = {Switch::HistoryLog, Switch::CardFullStop,  Switch::ChartBand, Switch::ChartMonth,
                           Switch::ChartYear,  Switch::ChartLifetime, Switch::ChartAxis, Switch::ChartFullScreen,
                           Switch::Weather};

bool fakeGet(const char *, int &http_status, char *body, size_t cap, size_t &len, bool &truncated) {
    const char *reply = "{\"main\":{\"temp\":7.5},\"dt\":1794380400}";
    http_status = 200;
    len = strlen(reply) < cap ? strlen(reply) : cap - 1;
    memcpy(body, reply, len);
    body[len] = '\0';
    truncated = false;
    return true;
}

struct Harness {
    FakeWebRequest request;
    StorageManager storage;
    WeatherManager weather;
    WebHandlerContext context;
    Harness() {
        storage.begin();
        weather.setHttpGet(fakeGet);
        weather.configure(false, String(""), false, 0, 0);
        context.server = &request;
        context.storage = &storage;
        context.weather = &weather;
    }
    FeatureSettings::Targets targets() { return FeatureSettings::Targets{storage, nullptr, weather}; }
    ArduinoJson::JsonDocument get(void (*fn)(WebHandlerContext &)) {
        fn(context);
        TEST_ASSERT_EQUAL_MESSAGE(200, request.response_status, request.response.c_str());
        return request.json();
    }
    void post(const char *body, void (*fn)(WebHandlerContext &, bool, const char *)) {
        request.args["plain"] = body;
        fn(context, false, "{\"busy\":true}");
        TEST_ASSERT_EQUAL_MESSAGE(200, request.response_status, request.response.c_str());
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

void test_device_switch_shows_on_the_web_page_and_touches_nothing_else() {
    for (Switch which : kAll) {
        StorageManager::resetTestPersistence();
        Harness h;
        TEST_ASSERT_TRUE(FeatureSettings::set(h.targets(), which, true));
        for (Switch other : kAll) {
            TEST_ASSERT_EQUAL(other == which, webShows(h, other));
            TEST_ASSERT_EQUAL(other == which, FeatureSettings::isOn(h.storage.config(), other));
        }
        TEST_ASSERT_TRUE(FeatureSettings::set(h.targets(), which, false));
        TEST_ASSERT_FALSE(webShows(h, which));
    }
}

void test_web_changes_show_on_the_device() {
    Harness h;
    h.post("{\"log_enabled\":true,\"full_action\":\"stop_recording\"}", WebDailyHistoryHandlers::handleSettingsPost);
    h.post("{\"band_enabled\":true,\"month_enabled\":false,\"year_enabled\":true,\"lifetime_enabled\":false,"
           "\"multi_enabled\":false,\"axis_enabled\":true,\"fullscreen_enabled\":true}",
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
    TEST_ASSERT_TRUE(FeatureSettings::isOn(cfg, Switch::Weather));
}

void test_device_weather_switch_keeps_the_key_and_place_and_reconfigures() {
    Harness h;
    h.post("{\"enabled\":false,\"api_key\":\"abc123\",\"location\":{\"lat\":39.7392,\"lon\":-104.9903,"
           "\"label\":\"Denver, Colorado, US\"}}",
           WebWeatherHandlers::handleSettingsPost);
    TEST_ASSERT_EQUAL_STRING("off", h.get(WebWeatherHandlers::handleSettingsGet)["status"].as<const char *>());
    TEST_ASSERT_TRUE(FeatureSettings::set(h.targets(), Switch::Weather, true));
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
           "\"multi_enabled\":true,\"axis_enabled\":false,\"fullscreen_enabled\":false}",
           WebChartsSettingsHandlers::handlePost);
    TEST_ASSERT_TRUE(FeatureSettings::set(h.targets(), Switch::ChartMonth, true));
    ArduinoJson::JsonDocument doc = h.get(WebChartsSettingsHandlers::handleGet);
    TEST_ASSERT_TRUE(doc["multi_enabled"].as<bool>());
    TEST_ASSERT_TRUE(doc["month_enabled"].as<bool>());
}

void test_card_full_switch_keeps_the_log_switch_and_back() {
    Harness h;
    h.post("{\"log_enabled\":true,\"full_action\":\"auto_delete\"}", WebDailyHistoryHandlers::handleSettingsPost);
    TEST_ASSERT_TRUE(FeatureSettings::set(h.targets(), Switch::CardFullStop, true));
    ArduinoJson::JsonDocument doc = h.get(WebDailyHistoryHandlers::handleSettingsGet);
    TEST_ASSERT_TRUE(doc["log_enabled"].as<bool>());
    TEST_ASSERT_EQUAL_STRING("stop_recording", doc["full_action"].as<const char *>());
    TEST_ASSERT_TRUE(FeatureSettings::set(h.targets(), Switch::CardFullStop, false));
    TEST_ASSERT_EQUAL_STRING("auto_delete",
                             h.get(WebDailyHistoryHandlers::handleSettingsGet)["full_action"].as<const char *>());
}

void test_history_restart_note_matches_the_web_page() {
    Harness h;
    // Not running in this harness (no long-term history attached).
    TEST_ASSERT_FALSE(h.get(WebDailyHistoryHandlers::handleSettingsGet)["restart_required"].as<bool>());
    TEST_ASSERT_FALSE(FeatureSettings::historyRestartRequired(h.storage.config(), false));
    TEST_ASSERT_TRUE(FeatureSettings::set(h.targets(), Switch::HistoryLog, true));
    TEST_ASSERT_TRUE(h.get(WebDailyHistoryHandlers::handleSettingsGet)["restart_required"].as<bool>());
    TEST_ASSERT_TRUE(FeatureSettings::historyRestartRequired(h.storage.config(), false));
    TEST_ASSERT_FALSE(FeatureSettings::historyRestartRequired(h.storage.config(), true));
}

void test_saved_switches_survive_a_restart() {
    {
        Harness h;
        TEST_ASSERT_TRUE(FeatureSettings::set(h.targets(), Switch::ChartLifetime, true));
        TEST_ASSERT_TRUE(FeatureSettings::set(h.targets(), Switch::HistoryLog, true));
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
    RUN_TEST(test_device_switch_shows_on_the_web_page_and_touches_nothing_else);
    RUN_TEST(test_web_changes_show_on_the_device);
    RUN_TEST(test_device_weather_switch_keeps_the_key_and_place_and_reconfigures);
    RUN_TEST(test_device_chart_switch_keeps_the_multi_chart_setting);
    RUN_TEST(test_card_full_switch_keeps_the_log_switch_and_back);
    RUN_TEST(test_history_restart_note_matches_the_web_page);
    RUN_TEST(test_saved_switches_survive_a_restart);
    return UNITY_END();
}
