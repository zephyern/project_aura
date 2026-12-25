// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "modules/DailyHistorySwitch.h"

#include "core/Logger.h"
#include "modules/ChartsHistory.h"
#include "modules/DailyExtremaHistory.h"
#include "modules/DailyHistoryStorage.h"
#include "modules/LongHistory.h"

namespace {
constexpr const char *kTag = "HistorySwitch";
}

DailyHistorySwitch::DailyHistorySwitch(LongHistory &long_history, DailyExtremaHistory &daily,
                                       DailyHistoryStorage &card)
    : long_(long_history), daily_(daily), card_(card) {}

bool DailyHistorySwitch::cardReady() const { return card_.isReady(); }

void DailyHistorySwitch::begin(ChartsHistory &charts, bool log_on, bool units_c,
                               StorageHealth::FullAction full_action) {
    std::lock_guard<std::mutex> guard(mutex_);
    // Units only while the log runs: the web download converts with the
    // current setting, and a later switch off starts with them.
    daily_.setPreferredUnitsC(units_c);
    long_.setFullAction(full_action);
    // Attached whether the log is on or not, so turning it on needs no restart.
    unavailable_ = !long_.attach(charts);
    if (!log_on) {
        if (!daily_.begin(card_, units_c)) {
            LOGE(kTag, "daily history busy at start; no daily history runs");
            return;
        }
        upstream_on_ = true;
        return;
    }
    if (unavailable_.load()) {
        // Logged by attach(). No daily history runs rather than silently the
        // upstream one: the page says the log could not start.
        LOGE(kTag, "history log is on but could not start; no daily history runs");
        return;
    }
    // The card is prepared (tail repair, last row) on the first poll once ready.
    if (!long_.setEnabled(true)) {
        LOGE(kTag, "history log could not start; no daily history runs");
        return;
    }
    log_on_ = true;
}

void DailyHistorySwitch::setFullAction(StorageHealth::FullAction full_action) {
    std::lock_guard<std::mutex> guard(mutex_);
    long_.setFullAction(full_action);
}

DailyHistorySwitch::Result DailyHistorySwitch::apply(bool log_on, StorageHealth::FullAction full_action) {
    std::lock_guard<std::mutex> guard(mutex_);
    long_.setFullAction(full_action);
    if (log_on) {
        if (log_on_.load()) return Result::Switched;
        if (unavailable_.load()) {
            LOGE(kTag, "history log not turned on: it could not attach at start");
            return Result::Unavailable;
        }
        // Stop the upstream daily history first: once end() returns it has
        // saved what was due and writes nothing more.
        if (upstream_on_.load()) {
            if (!daily_.end()) {
                LOGE(kTag, "daily history busy; history log not turned on");
                return Result::Busy;
            }
            upstream_on_ = false;
        }
        if (!long_.setEnabled(true)) {
            // Put back what ran before (the refusal is logged by setEnabled).
            if (daily_.begin(card_, daily_.preferredUnitsC())) {
                upstream_on_ = true;
            } else {
                LOGE(kTag, "daily history busy and could not be started again; no daily history runs");
            }
            return Result::Busy;
        }
        log_on_ = true;
        LOGI(kTag, "history log on");
        return Result::Switched;
    }
    if (upstream_on_.load()) return Result::Switched;
    // Stop the long-term history first: once setEnabled(false) returns its
    // writers are off and it writes nothing more.
    if (log_on_.load() && !long_.setEnabled(false)) return Result::Busy;
    const bool was_on = log_on_.load();
    log_on_ = false;
    if (!daily_.begin(card_, daily_.preferredUnitsC())) {
        LOGE(kTag, "daily history busy; history log not turned off");
        // Put back what ran before.
        if (was_on && long_.setEnabled(true)) {
            log_on_ = true;
        } else if (was_on) {
            LOGE(kTag, "history log could not be started again; no daily history runs");
        }
        return Result::Busy;
    }
    upstream_on_ = true;
    LOGI(kTag, "history log off; daily history on");
    return Result::Switched;
}
