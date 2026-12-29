// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/InternetHealth.h"

#include <WiFi.h>
#include <esp_heap_caps.h>

#include "core/Logger.h"
#include "core/SocketCensus.h"
#include "modules/NetworkManager.h"
#include "modules/WeatherApi.h"

void InternetHealth::poll(uint32_t now_ms, AuraNetworkManager &network, TimeManager::NtpOutcome ntp,
                          const WeatherManager::Snapshot &weather) {
    const bool link_up = network.isConnected();
    if (link_up != link_up_) {
        link_up_ = link_up;
        watchdog_.linkChanged(link_up, now_ms);
    }

    if (ntp == TimeManager::NtpOutcome::Synced) watchdog_.noteSuccess(now_ms);
    if (ntp == TimeManager::NtpOutcome::TimedOut) watchdog_.noteFailure(now_ms);

    if (weather.seq != weather_seq_) {
        weather_seq_ = weather.seq;
        switch (WeatherApi::pathEvidence(weather.status)) {
            case WeatherApi::PathEvidence::Reached: watchdog_.noteSuccess(now_ms); break;
            case WeatherApi::PathEvidence::Unreachable: watchdog_.noteFailure(now_ms); break;
            case WeatherApi::PathEvidence::None: break;
        }
    }

    const uint8_t failures = watchdog_.failures();
    const uint32_t failing_s = watchdog_.failingForMs(now_ms) / 1000UL;
    if (watchdog_.poll(now_ms) != InternetWatchdog::Action::Recover) return;

    const SocketCensus::Count sockets = SocketCensus::take();
    Logger::log(Logger::Warn, "Net",
                // Kept under Logger's 192-character message.
                "no internet %lus (%u failed NTP/weather); reconnect #%u; int RAM %u/%u; sock %d/%d; "
                "RSSI %d; IP %s gw %s",
                static_cast<unsigned long>(failing_s), static_cast<unsigned>(failures),
                static_cast<unsigned>(watchdog_.recoveries()),
                static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
                static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
                sockets.open, sockets.total, static_cast<int>(WiFi.RSSI()), WiFi.localIP().toString().c_str(),
                WiFi.gatewayIP().toString().c_str());
    network.requestInternetRecovery();
}
