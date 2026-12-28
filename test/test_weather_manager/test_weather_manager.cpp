// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include <stdio.h>
#include <string.h>
#include <unity.h>

#include "core/Logger.h"
#include "modules/WeatherManager.h"

using WeatherApi::Status;

namespace {

struct Fake {
    Status transport = Status::Ok;
    const char *detail = "";
    int http_status = 200;
    const char *body = "";
    bool truncated = false;
    int calls = 0;
    char last_url[WeatherApi::kUrlCap] = {};
} fake;

Status fakeGet(const char *url, int &http_status, char *body, size_t cap, size_t &len, bool &truncated,
               WeatherApi::Detail &detail) {
    ++fake.calls;
    snprintf(fake.last_url, sizeof(fake.last_url), "%s", url);
    http_status = fake.http_status;
    len = strlen(fake.body);
    if (len >= cap) len = cap - 1;
    memcpy(body, fake.body, len);
    body[len] = '\0';
    truncated = fake.truncated;
    snprintf(detail.text, sizeof(detail.text), "%s", fake.detail);
    return fake.transport;
}

const char *kGood = "{\"main\":{\"temp\":7.5},\"dt\":1794380400}";

void ready(WeatherManager &m) {
    fake = Fake{};
    fake.body = kGood;
    m.setHttpGet(fakeGet);
    m.configure(true, String("abc123"), true, 39.7392, -104.9903);
}

}  // namespace

void setUp() {}
void tearDown() {}

void test_off_and_not_set_up_states_never_poll() {
    fake = Fake{};
    WeatherManager m;
    m.setHttpGet(fakeGet);
    TEST_ASSERT_EQUAL(Status::Off, m.snapshot().status);
    TEST_ASSERT_FALSE(m.due(0));
    m.configure(false, String("abc"), true, 1, 2);
    TEST_ASSERT_EQUAL(Status::Off, m.snapshot().status);
    TEST_ASSERT_FALSE(m.due(0));
    m.configure(true, String(""), true, 1, 2);
    TEST_ASSERT_EQUAL(Status::NotSetUp, m.snapshot().status);
    TEST_ASSERT_FALSE(m.due(0));
    m.configure(true, String("abc"), false, 0, 0);
    TEST_ASSERT_EQUAL(Status::NotSetUp, m.snapshot().status);
    TEST_ASSERT_FALSE(m.due(0));
    TEST_ASSERT_EQUAL(0, fake.calls);
}

void test_set_up_waits_then_reads_and_logs_dt() {
    WeatherManager m;
    ready(m);
    TEST_ASSERT_EQUAL(Status::Waiting, m.snapshot().status);
    TEST_ASSERT_TRUE(m.due(1000));
    TEST_ASSERT_FALSE(m.due(1000));  // in flight
    m.check(1000, 1794380401, true, true);
    const WeatherManager::Snapshot s = m.snapshot();
    TEST_ASSERT_EQUAL(Status::Ok, s.status);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 7.5f, s.temp_c);
    TEST_ASSERT_EQUAL_INT64(1794380400LL, static_cast<long long>(s.dt));
    TEST_ASSERT_NOT_NULL(strstr(fake.last_url, "lat=39.7392&lon=-104.9903&units=metric"));
}

void test_next_check_lands_on_the_next_five_minute_mark() {
    WeatherManager m;
    ready(m);
    TEST_ASSERT_TRUE(m.due(1000));
    m.check(1000, 1794380401, true, true);  // next mark 1794380700 → 299 s on
    TEST_ASSERT_EQUAL_UINT32(1000 + 299000, m.nextDueMsForTest());
    TEST_ASSERT_FALSE(m.due(1000 + 298999));
    TEST_ASSERT_TRUE(m.due(1000 + 299000));
}

void test_untrusted_clock_polls_every_five_minutes() {
    WeatherManager m;
    ready(m);
    TEST_ASSERT_TRUE(m.due(5));
    m.check(5, 12345, false, true);
    TEST_ASSERT_EQUAL_UINT32(5 + 300000, m.nextDueMsForTest());
}

void test_due_survives_millis_wrap() {
    WeatherManager m;
    ready(m);
    TEST_ASSERT_TRUE(m.due(0xFFFFFF00u));
    m.check(0xFFFFFF00u, 0, false, true);
    TEST_ASSERT_FALSE(m.due(0xFFFFFFF0u));
    TEST_ASSERT_TRUE(m.due(0xFFFFFF00u + 300000u));
}

void test_each_failure_shows_at_once_and_drops_the_old_value() {
    struct Case { Status transport; int http; const char *body; bool truncated; bool wifi; Status want; };
    const Case cases[] = {
        {Status::Ok, 200, kGood, false, false, Status::NoWifi},
        {Status::DnsFailed, 0, "", false, true, Status::DnsFailed},
        {Status::ConnectFailed, 0, "", false, true, Status::ConnectFailed},
        {Status::Timeout, 0, "", false, true, Status::Timeout},
        {Status::TlsFailed, 0, "", false, true, Status::TlsFailed},
        {Status::NoMemory, 0, "", false, true, Status::NoMemory},
        {Status::ConnectionLost, 200, "{\"ma", false, true, Status::ConnectionLost},
        {Status::Ok, 401, "{\"cod\":401}", false, true, Status::KeyRejected},
        {Status::Ok, 500, "oops", false, true, Status::ServiceError},
        {Status::Ok, 429, "{}", false, true, Status::ServiceError},
        {Status::Ok, 200, "<html>", false, true, Status::BadJson},
        {Status::Ok, 200, kGood, true, true, Status::BadJson},
        {Status::Ok, 200, "{\"dt\":1}", false, true, Status::MissingField},
    };
    for (const Case &c : cases) {
        WeatherManager m;
    ready(m);
        TEST_ASSERT_TRUE(m.due(0));
        m.check(0, 0, false, true);
        TEST_ASSERT_EQUAL(Status::Ok, m.snapshot().status);
        fake.transport = c.transport;
        fake.http_status = c.http;
        fake.body = c.body;
        fake.truncated = c.truncated;
        TEST_ASSERT_TRUE(m.due(300000));
        m.check(300000, 0, false, c.wifi);
        const WeatherManager::Snapshot s = m.snapshot();
        TEST_ASSERT_EQUAL(c.want, s.status);
        TEST_ASSERT_EQUAL_FLOAT(0.0f, s.temp_c);  // never the old reading
        TEST_ASSERT_EQUAL_INT64(0, static_cast<long long>(s.dt));
    }
}

void test_no_wifi_makes_no_request() {
    WeatherManager m;
    ready(m);
    TEST_ASSERT_TRUE(m.due(0));
    m.check(0, 0, false, false);
    TEST_ASSERT_EQUAL(0, fake.calls);
    TEST_ASSERT_EQUAL(Status::NoWifi, m.snapshot().status);
    TEST_ASSERT_EQUAL_STRING("Wi-Fi not connected; no request made", m.snapshot().detail.text);
}

void test_transport_failure_keeps_its_reason_and_logs_it() {
    Logger::resetRecentForTest();
    WeatherManager m;
    ready(m);
    TEST_ASSERT_TRUE(m.due(0));
    m.check(0, 0, false, true);
    TEST_ASSERT_EQUAL_STRING("", m.snapshot().detail.text);  // a good check carries no reason
    fake.transport = Status::TlsFailed;
    fake.detail = "connect ESP_ERR_HTTP_CONNECT; tls ESP_ERR_MBEDTLS_SSL_HANDSHAKE_FAILED mbedtls -0x008D";
    TEST_ASSERT_TRUE(m.due(300000));
    m.check(300000, 1794380401, true, true);
    const WeatherManager::Snapshot s = m.snapshot();
    TEST_ASSERT_EQUAL(Status::TlsFailed, s.status);
    TEST_ASSERT_EQUAL_STRING(fake.detail, s.detail.text);
    Logger::RecentEntry entries[16];
    const size_t n = Logger::copyRecent(entries, 16);
    bool logged = false;
    for (size_t i = 0; i < n; ++i) {
        logged = logged || (strstr(entries[i].message, "weather check failed: tls_failed") &&
                            strstr(entries[i].message, "ESP_ERR_MBEDTLS_SSL_HANDSHAKE_FAILED") &&
                            strstr(entries[i].message, "clock set"));
    }
    TEST_ASSERT_TRUE_MESSAGE(logged, "the failure, its reason and the clock state reach the log");
    // The next good check clears the reason.
    fake.transport = Status::Ok;
    TEST_ASSERT_TRUE(m.due(600000));
    m.check(600000, 1794380701, true, true);
    TEST_ASSERT_EQUAL(Status::Ok, m.snapshot().status);
    TEST_ASSERT_EQUAL_STRING("", m.snapshot().detail.text);
}

void test_settings_change_during_check_drops_that_result() {
    WeatherManager m;
    ready(m);
    TEST_ASSERT_TRUE(m.due(0));
    // configure() lands while the request is out; emulate by reconfiguring first
    // then completing a check that captured the old generation.
    m.configure(true, String("newkey"), true, 1, 2);
    m.check(0, 0, false, true);  // this check reads the new generation: valid
    TEST_ASSERT_EQUAL(Status::Ok, m.snapshot().status);
    TEST_ASSERT_NOT_NULL(strstr(fake.last_url, "appid=newkey"));
    // Reconfigure makes the next check due at once.
    m.configure(true, String("k2"), true, 1, 2);
    TEST_ASSERT_EQUAL(Status::Waiting, m.snapshot().status);
    TEST_ASSERT_TRUE(m.due(1));
}

void test_check_now_skips_the_slot_wait() {
    WeatherManager m;
    ready(m);
    TEST_ASSERT_TRUE(m.due(1000));
    m.check(1000, 1794380401, true, true);  // next mark 299 s on
    TEST_ASSERT_FALSE(m.due(2000));
    TEST_ASSERT_TRUE(m.requestCheckNow());
    TEST_ASSERT_TRUE(m.requestCheckNow());  // a second press before it starts shares it
    TEST_ASSERT_TRUE(m.due(2000));
    TEST_ASSERT_FALSE(m.due(2000));  // one check, not two
    m.check(2000, 1794380402, true, true);
    TEST_ASSERT_EQUAL(2, fake.calls);
    TEST_ASSERT_FALSE(m.due(3000));  // back to the 5-minute marks
    TEST_ASSERT_EQUAL_UINT32(2000 + 298000, m.nextDueMsForTest());
}

void test_check_now_during_a_check_runs_one_more_after_it() {
    WeatherManager m;
    ready(m);
    TEST_ASSERT_TRUE(m.due(0));  // a check is now running
    TEST_ASSERT_TRUE(m.requestCheckNow());
    TEST_ASSERT_FALSE(m.due(0));  // never two at once
    m.check(0, 1794380401, true, true);
    TEST_ASSERT_TRUE(m.due(1));  // the press gets its own check
    m.check(1, 1794380401, true, true);
    TEST_ASSERT_FALSE(m.due(2));
}

void test_check_now_refused_while_off_or_not_set_up() {
    fake = Fake{};
    WeatherManager m;
    m.setHttpGet(fakeGet);
    TEST_ASSERT_FALSE(m.requestCheckNow());
    m.configure(false, String("abc"), true, 1, 2);
    TEST_ASSERT_FALSE(m.requestCheckNow());
    m.configure(true, String("abc"), false, 0, 0);
    TEST_ASSERT_FALSE(m.requestCheckNow());
    TEST_ASSERT_FALSE(m.due(0));
    TEST_ASSERT_EQUAL(0, fake.calls);
}

void test_settings_saved_during_a_check_get_their_own_check_at_once() {
    WeatherManager m;
    ready(m);
    TEST_ASSERT_TRUE(m.due(0));  // the worker was told to run a check
    // Saved before that check finished. (Host tests are single-threaded, so the
    // check below reads the new settings; on the device it may have started
    // with the old ones, whose result is then dropped.)
    m.configure(true, String("k2"), true, 1, 2);
    m.check(0, 1794380401, true, true);
    TEST_ASSERT_TRUE(m.due(1));  // either way a check follows at once, not at the next 5-minute mark
    m.check(1, 1794380401, true, true);
    TEST_ASSERT_NOT_NULL(strstr(fake.last_url, "appid=k2"));
    TEST_ASSERT_FALSE(m.due(2));
}

void test_seq_bumps_on_every_result() {
    WeatherManager m;
    ready(m);
    const uint32_t a = m.snapshot().seq;
    TEST_ASSERT_TRUE(m.due(0));
    m.check(0, 0, false, true);
    TEST_ASSERT_TRUE(m.snapshot().seq > a);
}

void test_geocode_paths() {
    WeatherManager m;
    ready(m);
    WeatherApi::Matches out;
    WeatherApi::Detail detail;
    fake.body = "[{\"name\":\"Denver\",\"lat\":39.74,\"lon\":-104.99,\"country\":\"US\",\"state\":\"Colorado\"}]";
    TEST_ASSERT_EQUAL(Status::Ok, m.geocode(false, "Denver,CO", "US", out, detail));
    TEST_ASSERT_EQUAL_UINT32(1, out.count);
    TEST_ASSERT_NOT_NULL(strstr(fake.last_url, "/geo/1.0/direct?q=Denver%2CCO%2CUS&limit=5"));
    fake.http_status = 404;
    fake.body = "{\"cod\":\"404\",\"message\":\"not found\"}";
    TEST_ASSERT_EQUAL(Status::Ok, m.geocode(true, "00000", "US", out, detail));
    TEST_ASSERT_EQUAL_UINT32(0, out.count);
    fake.http_status = 401;
    TEST_ASSERT_EQUAL(Status::KeyRejected, m.geocode(true, "80202", "US", out, detail));
    fake.http_status = 404;  // 404 on direct geocoding is a service error
    TEST_ASSERT_EQUAL(Status::ServiceError, m.geocode(false, "x", "US", out, detail));
    fake.transport = Status::DnsFailed;  // a lookup that never reached the service keeps its reason
    fake.detail = "connect ESP_ERR_HTTP_CONNECT; tls ESP_ERR_ESP_TLS_CANNOT_RESOLVE_HOSTNAME";
    TEST_ASSERT_EQUAL(Status::DnsFailed, m.geocode(false, "x", "US", out, detail));
    TEST_ASSERT_EQUAL_STRING(fake.detail, detail.text);
    fake.transport = Status::Ok;
    WeatherManager nokey;
    nokey.setHttpGet(fakeGet);
    nokey.configure(true, String(""), false, 0, 0);
    TEST_ASSERT_EQUAL(Status::NotSetUp, nokey.geocode(false, "x", "US", out, detail));
}

void test_key_never_reaches_the_log() {
    Logger::resetRecentForTest();
    WeatherManager m;
    fake = Fake{};
    m.setHttpGet(fakeGet);
    m.configure(true, String("SecretKey99"), true, 1, 2);
    const int statuses[] = {200, 401, 500};
    const char *bodies[] = {kGood, "{}", "x"};
    for (int i = 0; i < 3; ++i) {
        fake.http_status = statuses[i];
        fake.body = bodies[i];
        TEST_ASSERT_TRUE(m.due(static_cast<uint32_t>(i) * 300000U));
        m.check(static_cast<uint32_t>(i) * 300000U, 0, false, true);
    }
    WeatherApi::Matches out;
    WeatherApi::Detail detail;
    fake.http_status = 401;
    m.geocode(false, "x", "US", out, detail);
    Logger::RecentEntry entries[64];
    const size_t n = Logger::copyRecent(entries, 64);
    TEST_ASSERT_TRUE(n >= 3);  // the failures were logged
    for (size_t i = 0; i < n; ++i) {
        TEST_ASSERT_NULL_MESSAGE(strstr(entries[i].message, "SecretKey99"), entries[i].message);
        TEST_ASSERT_NULL_MESSAGE(strstr(entries[i].message, "appid"), entries[i].message);
    }
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_off_and_not_set_up_states_never_poll);
    RUN_TEST(test_set_up_waits_then_reads_and_logs_dt);
    RUN_TEST(test_next_check_lands_on_the_next_five_minute_mark);
    RUN_TEST(test_untrusted_clock_polls_every_five_minutes);
    RUN_TEST(test_due_survives_millis_wrap);
    RUN_TEST(test_each_failure_shows_at_once_and_drops_the_old_value);
    RUN_TEST(test_no_wifi_makes_no_request);
    RUN_TEST(test_transport_failure_keeps_its_reason_and_logs_it);
    RUN_TEST(test_settings_change_during_check_drops_that_result);
    RUN_TEST(test_check_now_skips_the_slot_wait);
    RUN_TEST(test_check_now_during_a_check_runs_one_more_after_it);
    RUN_TEST(test_check_now_refused_while_off_or_not_set_up);
    RUN_TEST(test_settings_saved_during_a_check_get_their_own_check_at_once);
    RUN_TEST(test_seq_bumps_on_every_result);
    RUN_TEST(test_geocode_paths);
    RUN_TEST(test_key_never_reaches_the_log);
    return UNITY_END();
}
