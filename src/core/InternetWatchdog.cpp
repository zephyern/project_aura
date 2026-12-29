// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/InternetWatchdog.h"

void InternetWatchdog::clearRun() {
    failures_ = 0;
    first_failure_ms_ = 0;
}

void InternetWatchdog::linkChanged(bool up, uint32_t) {
    // A reconnect we asked for comes back here too, so recoveries_ is kept:
    // only a success clears it.
    link_up_ = up;
    clearRun();
}

void InternetWatchdog::noteSuccess(uint32_t) {
    clearRun();
    recoveries_ = 0;
}

void InternetWatchdog::noteFailure(uint32_t now_ms) {
    if (!link_up_) return;  // "no Wi-Fi" is the link watcher's job, not ours
    if (failures_ == 0) first_failure_ms_ = now_ms;
    if (failures_ < UINT8_MAX) failures_++;
}

InternetWatchdog::Action InternetWatchdog::poll(uint32_t now_ms) {
    if (!link_up_ || failures_ < limits_.min_failures) return Action::None;
    if (now_ms - first_failure_ms_ < limits_.window_ms) return Action::None;
    clearRun();
    if (recoveries_ < UINT16_MAX) recoveries_++;
    return Action::Recover;
}
