// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cmath>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

#include "modules/WeatherApi.h"

// What the outdoor half of the temperature card shows for one weather result
// (docs/WEATHER.md): nothing while the setting is off, the value after a good
// check, otherwise the reason at once (never an older value). Pure, so it is
// host tested.
namespace UiOutdoorTemp {

enum class Message : uint8_t {
    None,       // show the value (or "---" while waiting)
    SetUp,      // "Set up on web page"
    NoInternet, // "No internet" (Wi-Fi not connected)
    BadKey,     // "Bad API key"
    Service,    // "Weather service error"
};

struct State {
    bool visible = false;   // weather is on: the card is split
    bool show_value = false;
    bool waiting = false;   // set up, first check not done: value shows "---"
    Message message = Message::None;
};

inline State resolve(WeatherApi::Status status) {
    using S = WeatherApi::Status;
    State s;
    s.visible = status != S::Off;
    switch (status) {
        case S::Off: break;
        case S::Ok: s.show_value = true; break;
        case S::Waiting: s.show_value = true; s.waiting = true; break;
        case S::NotSetUp: s.message = Message::SetUp; break;
        case S::NoWifi: s.message = Message::NoInternet; break;
        case S::KeyRejected: s.message = Message::BadKey; break;
        // Wi-Fi is up but the request failed. The card's short text says the
        // service could not be used; the exact reason is on the web page and
        // in the log (docs/WEATHER.md, "When a check fails").
        case S::DnsFailed:
        case S::ConnectFailed:
        case S::Timeout:
        case S::TlsFailed:
        case S::NoMemory:
        case S::ConnectionLost:
        case S::ServiceError:
        case S::BadJson:
        case S::MissingField: s.message = Message::Service; break;
    }
    return s;
}

// The outdoor status dot. Outdoor air has no comfort range, so the dot says
// how good the reading is instead.
enum class Dot : uint8_t {
    Neutral,  // grey: no reading yet (first check pending)
    Fresh,    // green: a good check, measured at most kFreshAgeS ago
    Stale,    // yellow: a good check, but the measurement is older than that,
              // or its age cannot be told (clock not set)
    Failed,   // red: the latest check failed; the card shows the reason
};

// The weather service's own measurement time (OWM "dt") may be this old and
// still count as fresh. Checks run every WeatherApi::kPollPeriodS.
constexpr time_t kFreshAgeS = 30 * 60;

inline Dot dot(WeatherApi::Status status, time_t measured, time_t now, bool time_trusted) {
    using S = WeatherApi::Status;
    switch (status) {
        case S::Off:
        case S::Waiting: return Dot::Neutral;
        case S::Ok: break;
        case S::NotSetUp:
        case S::NoWifi:
        case S::DnsFailed:
        case S::ConnectFailed:
        case S::Timeout:
        case S::TlsFailed:
        case S::NoMemory:
        case S::ConnectionLost:
        case S::KeyRejected:
        case S::ServiceError:
        case S::BadJson:
        case S::MissingField: return Dot::Failed;
    }
    if (!time_trusted || measured <= 0) return Dot::Stale;
    const time_t age = now - measured;
    // A small negative age is the service's clock running ahead of ours.
    return (age <= kFreshAgeS && age >= -kFreshAgeS) ? Dot::Fresh : Dot::Stale;
}

// How the dot is drawn. By day it is the plain colour, and a failure never
// blinks: it is about the data, not an alert. At night it dims the way the
// sensor dots do (UiController::night_alert_color): green goes grey, yellow
// goes faint, and only red stays bright.
enum class DotLook : uint8_t { Grey, Green, Yellow, NightYellow, Red };

inline DotLook dotLook(Dot dot, bool night) {
    switch (dot) {
        case Dot::Fresh: return night ? DotLook::Grey : DotLook::Green;
        case Dot::Stale: return night ? DotLook::NightYellow : DotLook::Yellow;
        case Dot::Failed: return DotLook::Red;
        case Dot::Neutral: break;
    }
    return DotLook::Grey;
}

// A temperature as the card shows it, indoor and outdoor alike: °C or °F,
// one decimal. False for a value that is not a number or a buffer that is
// too small.
inline bool formatTemperature(float temp_c, bool units_c, char *out, size_t size) {
    if (!out || size == 0 || !std::isfinite(temp_c)) return false;
    const float shown = units_c ? temp_c : (temp_c * 9.0f / 5.0f) + 32.0f;
    const int n = snprintf(out, size, "%.1f", static_cast<double>(shown));
    return n > 0 && static_cast<size_t>(n) < size;
}

}  // namespace UiOutdoorTemp
