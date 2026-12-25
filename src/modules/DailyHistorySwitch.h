// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdint.h>
#include <atomic>
#include <mutex>

#include "modules/StorageHealth.h"

class ChartsHistory;
class DailyExtremaHistory;
class DailyHistoryStorage;
class LongHistory;

// Which daily history runs, switched live (docs/LONG_HISTORY.md): the
// long-term history log when history.log_enabled is on, the upstream daily
// history when it is off. Only one of them writes the SD card at a time:
// a switch first stops the one running (its writes finish under its own
// lock and it lets go of the card), then starts the other. Switches are
// serialized by this object's mutex, so the device page and the web page
// can never switch at the same time.
class DailyHistorySwitch {
public:
    enum class Result : uint8_t {
        Switched,     // the requested history runs (also when it already did)
        Unavailable,  // the long-term history could not attach at start (logged); nothing changed
        Busy,         // a history was busy (a clear running, or its lock taken); nothing changed
    };

    DailyHistorySwitch(LongHistory &long_history, DailyExtremaHistory &daily, DailyHistoryStorage &card);

    // Once at start, after the card manager: attaches the long-term history to
    // the charts and starts the history `log_on` asks for. With the log on and
    // the long-term history unable to attach, no daily history runs (logged).
    void begin(ChartsHistory &charts, bool log_on, bool units_c, StorageHealth::FullAction full_action);

    // Starts the long-term history (`log_on`) or the upstream daily history.
    // The card-full action is applied either way.
    Result apply(bool log_on, StorageHealth::FullAction full_action);
    // The card-full action alone (history.full_action), applied at once.
    void setFullAction(StorageHealth::FullAction full_action);

    // The long-term history log is the one running.
    bool logOn() const { return log_on_.load(); }
    // The upstream daily history is the one running (the main loop feeds it).
    bool upstreamOn() const { return upstream_on_.load(); }
    // The long-term history could not attach at start; turning the log on fails.
    bool unavailable() const { return unavailable_.load(); }
    // The SD card is mounted and usable now.
    bool cardReady() const;

private:
    LongHistory &long_;
    DailyExtremaHistory &daily_;
    DailyHistoryStorage &card_;
    std::mutex mutex_;
    std::atomic<bool> log_on_{false};
    std::atomic<bool> upstream_on_{false};
    std::atomic<bool> unavailable_{false};
};
