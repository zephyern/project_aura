// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdint.h>

// Notices "Wi-Fi says connected, but nothing gets through" and asks for a
// Wi-Fi reconnect (docs/NETWORK_RECOVERY.md).
//
// WL_CONNECTED only means the station is associated with the router. On
// Dec 28, 2026 a 7-inch Aura stayed "connected" while every NTP sync timed out,
// every weather check failed before any HTTP answer, and its own web page
// stopped answering, until it was restarted by hand. Nothing in the firmware
// looked past the association, so the state lasted indefinitely.
//
// The watchdog is fed the outcome of the device's own internet traffic (NTP
// syncs, weather checks): a success proves the path works, a failure that got
// no answer at all counts against it. When the link is up and only failures
// have arrived for a whole window, it answers Recover once; after that it
// starts a new window, so a dead path is retried once per window, never in a
// tight loop. It sends no traffic of its own: with NTP and weather both off it
// never acts.
class InternetWatchdog {
public:
    enum class Action : uint8_t { None, Recover };

    struct Limits {
        // How long only-failures must last before a reconnect.
        uint32_t window_ms;
        // ...and how many failures that window needs, so one slow check
        // after a long quiet spell cannot trigger it.
        uint8_t min_failures;
    };

    static constexpr Limits kDefaultLimits{15UL * 60UL * 1000UL, 3};

    explicit InternetWatchdog(Limits limits = kDefaultLimits) : limits_(limits) {}

    // Station link went up or down. Either way the failures so far are about
    // a link that no longer exists, so the run starts over.
    void linkChanged(bool up, uint32_t now_ms);
    void noteSuccess(uint32_t now_ms);
    void noteFailure(uint32_t now_ms);
    Action poll(uint32_t now_ms);

    uint8_t failures() const { return failures_; }
    // Reconnects asked for since the last success.
    uint16_t recoveries() const { return recoveries_; }
    // How long the current only-failures run has lasted, 0 when none.
    uint32_t failingForMs(uint32_t now_ms) const { return failures_ == 0 ? 0 : now_ms - first_failure_ms_; }

private:
    void clearRun();

    Limits limits_;
    bool link_up_ = false;
    uint8_t failures_ = 0;
    uint32_t first_failure_ms_ = 0;
    uint16_t recoveries_ = 0;
};
