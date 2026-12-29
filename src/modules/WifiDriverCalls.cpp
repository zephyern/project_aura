// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

// Names a failed Wi-Fi driver call in the System Log (docs/NETWORK_RECOVERY.md,
// "Joining the network").
//
// Arduino's WiFi library calls esp_wifi_init, esp_wifi_start,
// esp_wifi_connect and esp_wifi_scan_start, and when one returns an error it
// only prints it to the serial port (log_e) and hands Aura a plain "false".
// So a join that failed because, say, esp_wifi_connect answered
// ESP_ERR_NO_MEM never said so on the device.
//
// The IDF build links with -Wl,--wrap for these four functions
// (main/CMakeLists.txt), so every call from outside the Wi-Fi library goes
// through the __wrap_ functions below: they call the real function, return its
// result unchanged, and log an error with the memory at that moment. Nothing
// about the calls themselves changes.

#if defined(AURA_WRAP_WIFI_DRIVER_CALLS)

#include <esp_err.h>
#include <esp_wifi.h>

#include <Arduino.h>

#include <atomic>

#include "core/InternalRam.h"
#include "core/Logger.h"
#include "core/WifiJoinLog.h"

extern "C" {
esp_err_t __real_esp_wifi_init(const wifi_init_config_t *config);
esp_err_t __real_esp_wifi_start(void);
esp_err_t __real_esp_wifi_connect(void);
esp_err_t __real_esp_wifi_scan_start(const wifi_scan_config_t *config, bool block);
}

namespace {

// Calls can come from Aura's network task and Arduino's event task; a simple
// spin flag keeps the gate consistent without taking a FreeRTOS lock here.
std::atomic_flag g_gate_busy = ATOMIC_FLAG_INIT;
WifiJoinLog::DriverErrorGate g_gate;

void report(WifiJoinLog::DriverCall call, esp_err_t err) {
    if (err == ESP_OK) return;
    const InternalRam::Snapshot snapshot = InternalRam::read();
    WifiJoinLog::RamNow ram;
    ram.internal_free = snapshot.free;
    ram.internal_largest = snapshot.largest;
    ram.psram_free = snapshot.psram_free;
    char line[WifiJoinLog::kLineMax + 1];
    WifiJoinLog::composeDriverError(line, sizeof(line), call, esp_err_to_name(err), ram);

    bool warn = true;
    if (!g_gate_busy.test_and_set(std::memory_order_acquire)) {
        warn = g_gate.shouldWarn(call, static_cast<int32_t>(err), millis());
        g_gate_busy.clear(std::memory_order_release);
    }
    Logger::log(warn ? Logger::Warn : Logger::Info, "WiFi", "%s", line);
}

}  // namespace

extern "C" esp_err_t __wrap_esp_wifi_init(const wifi_init_config_t *config) {
    const esp_err_t err = __real_esp_wifi_init(config);
    report(WifiJoinLog::DriverCall::Init, err);
    return err;
}

extern "C" esp_err_t __wrap_esp_wifi_start(void) {
    const esp_err_t err = __real_esp_wifi_start();
    report(WifiJoinLog::DriverCall::Start, err);
    return err;
}

extern "C" esp_err_t __wrap_esp_wifi_connect(void) {
    const esp_err_t err = __real_esp_wifi_connect();
    report(WifiJoinLog::DriverCall::Connect, err);
    return err;
}

extern "C" esp_err_t __wrap_esp_wifi_scan_start(const wifi_scan_config_t *config, bool block) {
    const esp_err_t err = __real_esp_wifi_scan_start(config, block);
    report(WifiJoinLog::DriverCall::ScanStart, err);
    return err;
}

#endif  // AURA_WRAP_WIFI_DRIVER_CALLS
