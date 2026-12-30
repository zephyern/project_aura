// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later
#include <unity.h>
#include <math.h>
#include <time.h>
#include <initializer_list>
#include "ui/UiOutdoorTemp.h"

using UiOutdoorTemp::Message;
using S = WeatherApi::Status;

void setUp() {}
void tearDown() {}

void test_off_keeps_the_card_whole() {
    const auto s = UiOutdoorTemp::resolve(S::Off);
    TEST_ASSERT_FALSE(s.visible);
    TEST_ASSERT_FALSE(s.show_value);
}

void test_good_check_shows_the_value() {
    const auto s = UiOutdoorTemp::resolve(S::Ok);
    TEST_ASSERT_TRUE(s.visible && s.show_value && !s.waiting);
    TEST_ASSERT_EQUAL(static_cast<int>(Message::None), static_cast<int>(s.message));
}

void test_waiting_shows_dashes_not_a_message() {
    const auto s = UiOutdoorTemp::resolve(S::Waiting);
    TEST_ASSERT_TRUE(s.visible && s.show_value && s.waiting);
    TEST_ASSERT_EQUAL(static_cast<int>(Message::None), static_cast<int>(s.message));
}

void test_every_failure_shows_its_reason_and_no_value() {
    const struct { S status; Message message; } cases[] = {
        {S::NotSetUp, Message::SetUp},      {S::NoWifi, Message::NoInternet},
        {S::KeyRejected, Message::BadKey},  {S::ServiceError, Message::Service},
        {S::BadJson, Message::Service},     {S::MissingField, Message::Service},
        // Wi-Fi up but the request failed: the card says the service could not
        // be used; the exact reason is on the web page and in the log.
        {S::DnsFailed, Message::Service},   {S::ConnectFailed, Message::Service},
        {S::Timeout, Message::Service},     {S::TlsFailed, Message::Service},
        {S::NoMemory, Message::Service},    {S::ConnectionLost, Message::Service},
    };
    for (const auto &c : cases) {
        const auto s = UiOutdoorTemp::resolve(c.status);
        TEST_ASSERT_TRUE(s.visible);
        TEST_ASSERT_FALSE(s.show_value);
        TEST_ASSERT_EQUAL(static_cast<int>(c.message), static_cast<int>(s.message));
    }
}

void test_value_uses_the_indoor_unit() {
    char buf[12];
    TEST_ASSERT_TRUE(UiOutdoorTemp::formatTemperature(-12.5f, true, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("-12.5", buf);
    TEST_ASSERT_TRUE(UiOutdoorTemp::formatTemperature(-12.5f, false, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("9.5", buf);
    TEST_ASSERT_FALSE(UiOutdoorTemp::formatTemperature(NAN, true, buf, sizeof(buf)));
    TEST_ASSERT_FALSE(UiOutdoorTemp::formatTemperature(1.0f, true, buf, 3));
}

void test_dot_is_neutral_before_any_reading() {
    using S = WeatherApi::Status;
    TEST_ASSERT_EQUAL(static_cast<int>(UiOutdoorTemp::Dot::Neutral),
                      static_cast<int>(UiOutdoorTemp::dot(S::Off, 0, 1000, true)));
    TEST_ASSERT_EQUAL(static_cast<int>(UiOutdoorTemp::Dot::Neutral),
                      static_cast<int>(UiOutdoorTemp::dot(S::Waiting, 0, 1000, true)));
}

void test_dot_is_red_for_every_failure() {
    using S = WeatherApi::Status;
    for (S s : {S::NotSetUp, S::NoWifi, S::DnsFailed, S::ConnectFailed, S::Timeout, S::TlsFailed,
                S::NoMemory, S::ConnectionLost, S::KeyRejected, S::ServiceError, S::BadJson, S::MissingField}) {
        // Even with a recent measurement time from an earlier good check.
        TEST_ASSERT_EQUAL(static_cast<int>(UiOutdoorTemp::Dot::Failed),
                          static_cast<int>(UiOutdoorTemp::dot(s, 1000000, 1000060, true)));
    }
}

void test_dot_ages_from_green_to_yellow() {
    using S = WeatherApi::Status;
    const time_t now = 1800000000;
    const time_t limit = UiOutdoorTemp::kFreshAgeS;
    TEST_ASSERT_EQUAL(static_cast<int>(UiOutdoorTemp::Dot::Fresh),
                      static_cast<int>(UiOutdoorTemp::dot(S::Ok, now - 600, now, true)));
    TEST_ASSERT_EQUAL(static_cast<int>(UiOutdoorTemp::Dot::Fresh),
                      static_cast<int>(UiOutdoorTemp::dot(S::Ok, now - limit, now, true)));
    TEST_ASSERT_EQUAL(static_cast<int>(UiOutdoorTemp::Dot::Stale),
                      static_cast<int>(UiOutdoorTemp::dot(S::Ok, now - limit - 1, now, true)));
    // The service's clock a little ahead of ours still counts as fresh.
    TEST_ASSERT_EQUAL(static_cast<int>(UiOutdoorTemp::Dot::Fresh),
                      static_cast<int>(UiOutdoorTemp::dot(S::Ok, now + 60, now, true)));
    TEST_ASSERT_EQUAL(static_cast<int>(UiOutdoorTemp::Dot::Stale),
                      static_cast<int>(UiOutdoorTemp::dot(S::Ok, now + limit + 1, now, true)));
}

void test_dot_is_yellow_when_the_age_cannot_be_told() {
    using S = WeatherApi::Status;
    TEST_ASSERT_EQUAL(static_cast<int>(UiOutdoorTemp::Dot::Stale),
                      static_cast<int>(UiOutdoorTemp::dot(S::Ok, 1800000000, 1800000000, false)));
    TEST_ASSERT_EQUAL(static_cast<int>(UiOutdoorTemp::Dot::Stale),
                      static_cast<int>(UiOutdoorTemp::dot(S::Ok, 0, 1800000000, true)));
}

void test_dot_look_by_day_is_the_plain_colour() {
    using UiOutdoorTemp::Dot;
    using L = UiOutdoorTemp::DotLook;
    TEST_ASSERT_EQUAL(static_cast<int>(L::Grey), static_cast<int>(UiOutdoorTemp::dotLook(Dot::Neutral, false)));
    TEST_ASSERT_EQUAL(static_cast<int>(L::Green), static_cast<int>(UiOutdoorTemp::dotLook(Dot::Fresh, false)));
    TEST_ASSERT_EQUAL(static_cast<int>(L::Yellow), static_cast<int>(UiOutdoorTemp::dotLook(Dot::Stale, false)));
    TEST_ASSERT_EQUAL(static_cast<int>(L::Red), static_cast<int>(UiOutdoorTemp::dotLook(Dot::Failed, false)));
}

// At night the dot dims like the sensor dots: a good reading is grey, not a
// bright green beside every other grey dot; only a failure stays bright.
void test_dot_look_at_night_dims_like_the_sensor_dots() {
    using UiOutdoorTemp::Dot;
    using L = UiOutdoorTemp::DotLook;
    TEST_ASSERT_EQUAL(static_cast<int>(L::Grey), static_cast<int>(UiOutdoorTemp::dotLook(Dot::Neutral, true)));
    TEST_ASSERT_EQUAL(static_cast<int>(L::Grey), static_cast<int>(UiOutdoorTemp::dotLook(Dot::Fresh, true)));
    TEST_ASSERT_EQUAL(static_cast<int>(L::NightYellow), static_cast<int>(UiOutdoorTemp::dotLook(Dot::Stale, true)));
    TEST_ASSERT_EQUAL(static_cast<int>(L::Red), static_cast<int>(UiOutdoorTemp::dotLook(Dot::Failed, true)));
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_off_keeps_the_card_whole);
    RUN_TEST(test_good_check_shows_the_value);
    RUN_TEST(test_waiting_shows_dashes_not_a_message);
    RUN_TEST(test_every_failure_shows_its_reason_and_no_value);
    RUN_TEST(test_value_uses_the_indoor_unit);
    RUN_TEST(test_dot_is_neutral_before_any_reading);
    RUN_TEST(test_dot_is_red_for_every_failure);
    RUN_TEST(test_dot_ages_from_green_to_yellow);
    RUN_TEST(test_dot_is_yellow_when_the_age_cannot_be_told);
    RUN_TEST(test_dot_look_by_day_is_the_plain_colour);
    RUN_TEST(test_dot_look_at_night_dims_like_the_sensor_dots);
    return UNITY_END();
}
