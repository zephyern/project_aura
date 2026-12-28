// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include <unity.h>
#include <ArduinoJson.h>
#include <algorithm>
#include <cstring>
#include <map>
#include <utility>
#include <vector>

#include "ArduinoMock.h"
#include "modules/StorageManager.h"
#include "modules/WeatherManager.h"
#include "web/FakeWebRequest.h"
#include "web/WebContext.h"
#include "web/WebWeatherHandlers.h"

namespace {

const char *kGood = "{\"main\":{\"temp\":7.5},\"dt\":1794380400}";
int g_status = 200;
const char *g_body = kGood;
int g_calls = 0;

WeatherApi::Status g_transport = WeatherApi::Status::Ok;
const char *g_detail = "";

WeatherApi::Status fakeGet(const char *, int &http_status, char *body, size_t cap, size_t &len, bool &truncated,
                           WeatherApi::Detail &detail) {
    ++g_calls;
    http_status = g_status;
    len = std::min(strlen(g_body), cap - 1);
    memcpy(body, g_body, len);
    body[len] = '\0';
    truncated = false;
    snprintf(detail.text, sizeof(detail.text), "%s", g_detail);
    return g_transport;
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
        g_status = 200;
        g_body = kGood;
        g_calls = 0;
        g_transport = WeatherApi::Status::Ok;
        g_detail = "";
    }
    void post(const char *body, void (*fn)(WebHandlerContext &, bool, const char *)) {
        request.args["plain"] = body;
        fn(context, false, "{\"busy\":true}");
    }
};

}  // namespace

void setUp() {}
void tearDown() {}

void test_get_starts_off_with_nothing_saved() {
    Harness h;
    WebWeatherHandlers::handleSettingsGet(h.context);
    TEST_ASSERT_EQUAL(200, h.request.response_status);
    ArduinoJson::JsonDocument doc = h.request.json();
    TEST_ASSERT_FALSE(doc["enabled"].as<bool>());
    TEST_ASSERT_FALSE(doc["key_saved"].as<bool>());
    TEST_ASSERT_FALSE(doc["location_set"].as<bool>());
    TEST_ASSERT_EQUAL_STRING("off", doc["status"].as<const char *>());
}

void test_save_key_and_place_never_echoes_the_key() {
    Harness h;
    h.post("{\"enabled\":true,\"api_key\":\"SecretKey99\",\"location\":{\"lat\":39.7392,\"lon\":-104.9903,"
           "\"label\":\"Denver, Colorado, US\"}}",
           WebWeatherHandlers::handleSettingsPost);
    TEST_ASSERT_EQUAL_MESSAGE(200, h.request.response_status, h.request.response.c_str());
    TEST_ASSERT_NULL(strstr(h.request.response.c_str(), "SecretKey99"));
    ArduinoJson::JsonDocument doc = h.request.json();
    TEST_ASSERT_TRUE(doc["key_saved"].as<bool>());
    TEST_ASSERT_EQUAL_STRING("waiting", doc["status"].as<const char *>());
    TEST_ASSERT_EQUAL_STRING("Denver, Colorado, US", doc["place_label"].as<const char *>());
    WebWeatherHandlers::handleSettingsGet(h.context);
    TEST_ASSERT_NULL(strstr(h.request.response.c_str(), "SecretKey99"));
    TEST_ASSERT_EQUAL_STRING("SecretKey99", h.storage.config().weather_api_key.c_str());
}

void test_settings_post_is_strict() {
    struct Case { const char *body; const char *error_part; };
    const Case cases[] = {
        {"{}", "enabled"},
        {"{\"enabled\":\"yes\"}", "enabled"},
        {"{\"enabled\":true,\"colour\":1}", "Unknown field: colour"},
        {"{\"enabled\":true,\"api_key\":\"has space\"}", ""},
        {"{\"enabled\":true,\"location\":{\"lat\":91,\"lon\":0,\"label\":\"x\"}}", ""},
        {"{\"enabled\":true,\"location\":{\"lat\":1,\"lon\":2}}", "location"},
        {"{\"enabled\":true,\"location\":{\"lat\":1,\"lon\":2,\"label\":\"x\",\"zip\":1}}", "Unknown field: zip"},
        {"[1]", "JSON object"},
    };
    for (const Case &c : cases) {
        Harness h;
        h.post(c.body, WebWeatherHandlers::handleSettingsPost);
        TEST_ASSERT_EQUAL_MESSAGE(400, h.request.response_status, c.body);
        TEST_ASSERT_NOT_NULL_MESSAGE(strstr(h.request.response.c_str(), c.error_part), h.request.response.c_str());
        TEST_ASSERT_FALSE(h.storage.config().weather_enabled);
    }
}

void test_geocode_needs_a_key_then_lists_matches() {
    Harness h;
    h.post("{\"kind\":\"city\",\"query\":\"Denver,CO\",\"country\":\"US\"}", WebWeatherHandlers::handleGeocode);
    TEST_ASSERT_EQUAL(409, h.request.response_status);
    TEST_ASSERT_EQUAL(0, g_calls);

    h.post("{\"enabled\":false,\"api_key\":\"abc123\"}", WebWeatherHandlers::handleSettingsPost);
    TEST_ASSERT_EQUAL(200, h.request.response_status);
    g_body = "[{\"name\":\"Denver\",\"lat\":39.74,\"lon\":-104.99,\"country\":\"US\",\"state\":\"Colorado\"}]";
    h.post("{\"kind\":\"city\",\"query\":\"Denver,CO\",\"country\":\"US\"}", WebWeatherHandlers::handleGeocode);
    TEST_ASSERT_EQUAL_MESSAGE(200, h.request.response_status, h.request.response.c_str());
    ArduinoJson::JsonDocument doc = h.request.json();
    TEST_ASSERT_EQUAL(1, doc["matches"].size());
    TEST_ASSERT_EQUAL_STRING("Denver, Colorado, US", doc["matches"][0]["label"].as<const char *>());

    g_status = 401;
    h.post("{\"kind\":\"zip\",\"query\":\"80202\",\"country\":\"US\"}", WebWeatherHandlers::handleGeocode);
    TEST_ASSERT_EQUAL(502, h.request.response_status);
    TEST_ASSERT_NOT_NULL(strstr(h.request.response.c_str(), "Bad API key"));

    h.post("{\"kind\":\"town\",\"query\":\"x\",\"country\":\"US\"}", WebWeatherHandlers::handleGeocode);
    TEST_ASSERT_EQUAL(400, h.request.response_status);
    h.post("{\"kind\":\"zip\",\"query\":\"80202\"}", WebWeatherHandlers::handleGeocode);
    TEST_ASSERT_EQUAL(400, h.request.response_status);
}

void test_failed_check_names_its_reason() {
    Harness h;
    h.post("{\"enabled\":true,\"api_key\":\"abc123\",\"location\":{\"lat\":1,\"lon\":2,\"label\":\"X\"}}",
           WebWeatherHandlers::handleSettingsPost);
    TEST_ASSERT_EQUAL(200, h.request.response_status);
    g_transport = WeatherApi::Status::TlsFailed;
    g_detail = "connect ESP_ERR_HTTP_CONNECT; tls ESP_ERR_MBEDTLS_SSL_HANDSHAKE_FAILED -0x008D";
    TEST_ASSERT_TRUE(h.weather.due(0));
    h.weather.check(0, 0, false, true);
    WebWeatherHandlers::handleSettingsGet(h.context);
    ArduinoJson::JsonDocument doc = h.request.json();
    TEST_ASSERT_EQUAL_STRING("tls_failed", doc["status"].as<const char *>());
    TEST_ASSERT_EQUAL_STRING("Secure connection (TLS) failed", doc["status_text"].as<const char *>());
    TEST_ASSERT_EQUAL_STRING(g_detail, doc["detail"].as<const char *>());

    g_transport = WeatherApi::Status::DnsFailed;
    g_detail = "connect ESP_ERR_HTTP_CONNECT; tls ESP_ERR_ESP_TLS_CANNOT_RESOLVE_HOSTNAME";
    h.post("{\"kind\":\"city\",\"query\":\"Denver\",\"country\":\"US\"}", WebWeatherHandlers::handleGeocode);
    TEST_ASSERT_EQUAL(502, h.request.response_status);
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(h.request.response.c_str(), "Weather server name not found (DNS)"),
                                 h.request.response.c_str());
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(h.request.response.c_str(), "CANNOT_RESOLVE_HOSTNAME"),
                                 h.request.response.c_str());

    // A good check drops the reason from the answer.
    g_transport = WeatherApi::Status::Ok;
    TEST_ASSERT_TRUE(h.weather.due(300000));
    h.weather.check(300000, 0, false, true);
    WebWeatherHandlers::handleSettingsGet(h.context);
    doc = h.request.json();
    TEST_ASSERT_EQUAL_STRING("ok", doc["status"].as<const char *>());
    TEST_ASSERT_TRUE(doc["detail"].isNull());
}

void test_check_now_starts_a_check_and_reports_it_through_seq() {
    Harness h;
    h.post("{}", WebWeatherHandlers::handleCheckNow);
    TEST_ASSERT_EQUAL(409, h.request.response_status);  // off
    TEST_ASSERT_NOT_NULL(strstr(h.request.response.c_str(), "off or not set up"));

    h.post("{\"enabled\":true,\"api_key\":\"abc123\",\"location\":{\"lat\":1,\"lon\":2,\"label\":\"X\"}}",
           WebWeatherHandlers::handleSettingsPost);
    TEST_ASSERT_TRUE(h.weather.due(0));
    h.weather.check(0, 1794380401, true, true);
    TEST_ASSERT_FALSE(h.weather.due(1000));  // next check waits for the 5-minute mark

    h.post("{\"now\":true}", WebWeatherHandlers::handleCheckNow);
    TEST_ASSERT_EQUAL(400, h.request.response_status);
    TEST_ASSERT_NOT_NULL(strstr(h.request.response.c_str(), "Unknown field: now"));

    h.post("{}", WebWeatherHandlers::handleCheckNow);
    TEST_ASSERT_EQUAL_MESSAGE(202, h.request.response_status, h.request.response.c_str());
    ArduinoJson::JsonDocument doc = h.request.json();
    const uint32_t seq = doc["seq"].as<uint32_t>();
    TEST_ASSERT_TRUE(h.weather.due(1000));  // due at once
    g_transport = WeatherApi::Status::Timeout;
    g_detail = "connect ESP_ERR_HTTP_CONNECT; tls ESP_ERR_ESP_TLS_CONNECTION_TIMEOUT";
    h.weather.check(1000, 1794380402, true, true);
    WebWeatherHandlers::handleSettingsGet(h.context);
    doc = h.request.json();
    TEST_ASSERT_TRUE(doc["seq"].as<uint32_t>() != seq);
    TEST_ASSERT_EQUAL_STRING("timeout", doc["status"].as<const char *>());
    TEST_ASSERT_EQUAL_STRING(g_detail, doc["detail"].as<const char *>());
}

void test_ota_busy_blocks_writes() {
    Harness h;
    h.request.args["plain"] = "{\"enabled\":true}";
    WebWeatherHandlers::handleSettingsPost(h.context, true, "{\"busy\":true}");
    TEST_ASSERT_EQUAL(503, h.request.response_status);
    TEST_ASSERT_FALSE(h.storage.config().weather_enabled);
    h.request.args["plain"] = "{}";
    WebWeatherHandlers::handleCheckNow(h.context, true, "{\"busy\":true}");
    TEST_ASSERT_EQUAL(503, h.request.response_status);
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_get_starts_off_with_nothing_saved);
    RUN_TEST(test_save_key_and_place_never_echoes_the_key);
    RUN_TEST(test_settings_post_is_strict);
    RUN_TEST(test_geocode_needs_a_key_then_lists_matches);
    RUN_TEST(test_failed_check_names_its_reason);
    RUN_TEST(test_check_now_starts_a_check_and_reports_it_through_seq);
    RUN_TEST(test_ota_busy_blocks_writes);
    return UNITY_END();
}
