// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdint.h>

// When TimeManager starts the next NTP sync (docs/NETWORK_RECOVERY.md).
//
// A sync that timed out waits `retry_ms` from its start before the next try,
// whether or not an earlier sync ever succeeded. Before this rule a device
// that had synced once retried straight after every timeout (its last success
// was always more than `interval_ms` ago), so a dead network filled the log
// with "NTP sync timeout" every ~10 s.
namespace NtpSchedule {

// `last_sync_ms` / `last_attempt_ms`: millis() of the last success / start of
// the last try, 0 for never. `last_failed`: the last try timed out.
inline bool syncDue(uint32_t now_ms, uint32_t last_sync_ms, uint32_t last_attempt_ms, bool last_failed,
                    uint32_t retry_ms, uint32_t interval_ms) {
    if (last_failed || last_sync_ms == 0) {
        return last_attempt_ms == 0 || (now_ms - last_attempt_ms) >= retry_ms;
    }
    return (now_ms - last_sync_ms) >= interval_ms;
}

}  // namespace NtpSchedule
