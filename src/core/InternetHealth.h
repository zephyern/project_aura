// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdint.h>

#include "core/InternetWatchdog.h"
#include "modules/TimeManager.h"
#include "modules/WeatherManager.h"

class AuraNetworkManager;

// Device glue for InternetWatchdog (docs/NETWORK_RECOVERY.md): feeds it the
// main loop's NTP and weather outcomes, and when it says Recover, logs why
// (how long, free internal RAM, open sockets, signal, address) and asks the
// network manager to reconnect Wi-Fi. Main loop only.
class InternetHealth {
public:
    void poll(uint32_t now_ms, AuraNetworkManager &network, TimeManager::NtpOutcome ntp,
              const WeatherManager::Snapshot &weather);

private:
    InternetWatchdog watchdog_;
    bool link_up_ = false;
    uint32_t weather_seq_ = 0;
};
