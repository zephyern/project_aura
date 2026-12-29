// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/WifiJoinLog.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

namespace WifiJoinLog {

namespace {

struct ReasonText {
    uint32_t reason;
    const char *name;
    const char *hint;
};

// Names match Arduino's WiFi.disconnectReasonName() for these codes, so the
// System Log and the serial log use the same words.
constexpr ReasonText kReasons[] = {
    {kReasonAuthExpire, "AUTH_EXPIRE", "no answer to login"},
    {kReasonAuthLeave, "AUTH_LEAVE", "router ended login"},
    {kReasonInactivity, "ASSOC_EXPIRE", "router stopped answering"},
    {kReasonAssocLeave, "ASSOC_LEAVE", nullptr},
    {kReasonHandshakeTimeout4Way, "4WAY_HANDSHAKE_TIMEOUT", "password check timed out"},
    {kReasonStaLeaving, "STA_LEAVING", nullptr},
    {kReasonBeaconTimeout, "BEACON_TIMEOUT", "router went quiet"},
    {kReasonNoApFound, "NO_AP_FOUND", "network not seen"},
    {kReasonAuthFail, "AUTH_FAIL", "password or security refused"},
    {kReasonAssocFail, "ASSOC_FAIL", "router refused to connect"},
    {kReasonHandshakeTimeout, "HANDSHAKE_TIMEOUT", "password check timed out"},
    {kReasonConnectionFail, "CONNECTION_FAIL", nullptr},
    {kReasonNoApCompatibleSecurity, "NO_AP_FOUND_W_COMPATIBLE_SECURITY", "security type not supported"},
    {kReasonNoApAuthmodeThreshold, "NO_AP_FOUND_IN_AUTHMODE_THRESHOLD", "security below minimum"},
    {kReasonNoApRssiThreshold, "NO_AP_FOUND_IN_RSSI_THRESHOLD", "signal too weak"},
};

const ReasonText *findReason(uint32_t reason) {
    for (const ReasonText &entry : kReasons) {
        if (entry.reason == reason) {
            return &entry;
        }
    }
    return nullptr;
}

// Appends with snprintf semantics; `used` stays <= out_size - 1.
void append(char *out, size_t out_size, size_t &used, const char *fmt, ...)
    __attribute__((format(printf, 4, 5)));

void append(char *out, size_t out_size, size_t &used, const char *fmt, ...) {
    if (used + 1 >= out_size) {
        return;
    }
    va_list args;
    va_start(args, fmt);
    const int n = vsnprintf(out + used, out_size - used, fmt, args);
    va_end(args);
    if (n < 0) {
        return;
    }
    used += static_cast<size_t>(n);
    if (used >= out_size) {
        used = out_size - 1;
    }
}

} // namespace

const char *reasonName(uint32_t reason) {
    const ReasonText *entry = findReason(reason);
    return entry ? entry->name : nullptr;
}

const char *reasonHint(uint32_t reason) {
    const ReasonText *entry = findReason(reason);
    return entry ? entry->hint : nullptr;
}

bool isOwnDisconnect(uint32_t reason, bool requested, uint32_t requested_at_ms, uint32_t now_ms) {
    if (reason != kReasonStaLeaving && reason != kReasonAssocLeave) {
        return false;
    }
    return requested && static_cast<uint32_t>(now_ms - requested_at_ms) <= kOwnDisconnectWindowMs;
}

void ReasonTally::clear() {
    for (size_t i = 0; i < kSlots; ++i) {
        reasons_[i] = 0;
        counts_[i] = 0;
    }
    other_ = 0;
}

void ReasonTally::add(uint32_t reason, uint16_t count) {
    if (count == 0) {
        return;
    }
    for (size_t i = 0; i < kSlots; ++i) {
        if (counts_[i] != 0 && reasons_[i] == reason) {
            counts_[i] = (counts_[i] > UINT16_MAX - count) ? UINT16_MAX : counts_[i] + count;
            return;
        }
    }
    for (size_t i = 0; i < kSlots; ++i) {
        if (counts_[i] == 0) {
            reasons_[i] = reason;
            counts_[i] = count;
            return;
        }
    }
    other_ = (other_ > UINT16_MAX - count) ? UINT16_MAX : other_ + count;
}

void ReasonTally::addAll(const ReasonTally &other) {
    for (size_t i = 0; i < kSlots; ++i) {
        if (other.counts_[i] != 0) {
            add(other.reasons_[i], other.counts_[i]);
        }
    }
    other_ = (other_ > UINT16_MAX - other.other_) ? UINT16_MAX : other_ + other.other_;
}

uint16_t ReasonTally::total() const {
    uint32_t sum = other_;
    for (size_t i = 0; i < kSlots; ++i) {
        sum += counts_[i];
    }
    return sum > UINT16_MAX ? UINT16_MAX : static_cast<uint16_t>(sum);
}

size_t ReasonTally::format(char *out, size_t out_size) const {
    if (!out || out_size == 0) {
        return 0;
    }
    out[0] = '\0';
    size_t used = 0;
    if (empty()) {
        append(out, out_size, used, "no reason reported");
        return used;
    }

    // Most frequent first; ties keep the order they were first seen.
    bool printed[kSlots] = {};
    bool first = true;
    for (size_t round = 0; round < kSlots; ++round) {
        size_t best = kSlots;
        for (size_t i = 0; i < kSlots; ++i) {
            if (counts_[i] == 0 || printed[i]) continue;
            if (best == kSlots || counts_[i] > counts_[best]) best = i;
        }
        if (best == kSlots) break;
        printed[best] = true;
        const char *name = reasonName(reasons_[best]);
        const char *hint = reasonHint(reasons_[best]);
        append(out, out_size, used, "%s%ux ", first ? "" : ", ", static_cast<unsigned>(counts_[best]));
        if (name) {
            append(out, out_size, used, "%s", name);
        } else {
            append(out, out_size, used, "reason %lu", static_cast<unsigned long>(reasons_[best]));
        }
        if (hint) {
            append(out, out_size, used, " (%s)", hint);
        }
        first = false;
    }
    if (other_ != 0) {
        append(out, out_size, used, "%s%ux other", first ? "" : ", ", static_cast<unsigned>(other_));
    }
    return used;
}

void JoinStreak::noteAttemptFailed(uint32_t now_ms, const ReasonTally &reasons) {
    if (attempts_ == 0) {
        first_failure_ms_ = now_ms;
        last_summary_ms_ = now_ms;
        background_failures_ = 0;
        reasons_.clear();
    }
    if (attempts_ < UINT16_MAX) {
        attempts_++;
    }
    reasons_.addAll(reasons);
}

JoinStreak::Show JoinStreak::showBackgroundFailure(uint32_t now_ms) {
    if (background_failures_ < UINT16_MAX) {
        background_failures_++;
    }
    if (background_failures_ <= limits_.shown_failures) {
        last_summary_ms_ = now_ms;
        shown_ = true;
        return Show::Warn;
    }
    if (static_cast<uint32_t>(now_ms - last_summary_ms_) >= limits_.summary_every_ms) {
        last_summary_ms_ = now_ms;
        shown_ = true;
        return Show::Summary;
    }
    return Show::Quiet;
}

uint16_t JoinStreak::noteJoined(uint32_t now_ms, uint32_t &failing_for_ms) {
    const uint16_t failed = attempts_;
    failing_for_ms = failingForMs(now_ms);
    clear();
    return failed;
}

void JoinStreak::clear() {
    attempts_ = 0;
    background_failures_ = 0;
    first_failure_ms_ = 0;
    last_summary_ms_ = 0;
    shown_ = false;
    reasons_.clear();
}

size_t formatDuration(uint32_t ms, char *out, size_t out_size) {
    if (!out || out_size == 0) {
        return 0;
    }
    const uint32_t seconds = ms / 1000UL;
    int n = 0;
    if (seconds < 60UL) {
        n = snprintf(out, out_size, "%lu s", static_cast<unsigned long>(seconds));
    } else if (seconds < 3600UL) {
        n = snprintf(out, out_size, "%lu min", static_cast<unsigned long>(seconds / 60UL));
    } else {
        const unsigned long hours = seconds / 3600UL;
        const unsigned long minutes = (seconds % 3600UL) / 60UL;
        n = minutes == 0 ? snprintf(out, out_size, "%lu h", hours)
                         : snprintf(out, out_size, "%lu h %lu min", hours, minutes);
    }
    if (n < 0) {
        out[0] = '\0';
        return 0;
    }
    return static_cast<size_t>(n) >= out_size ? out_size - 1 : static_cast<size_t>(n);
}

} // namespace WifiJoinLog
