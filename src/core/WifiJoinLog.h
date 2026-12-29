// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stddef.h>
#include <stdint.h>

// What the System Log says when Aura cannot join its Wi-Fi network
// (docs/NETWORK_RECOVERY.md, "Joining the network").
//
// The System Log screen only lists warnings and errors. On Dec 29, 2026 a
// 7-inch Aura spent a long time unable to join its home network, and the
// screen showed two warnings every 30 seconds: "STA disconnected (reason=36
// STA_LEAVING ...)" and "connect transient failed early, enter error state".
// Neither said why. The driver's real reasons (no answer to the login, network
// not seen, ...) were logged at Info, so the screen hid them; and reason 36 was
// Aura's own WiFi.disconnect() ending the failed attempt, logged as if the
// router had dropped it.
//
// Pure helpers, so the wording and the decisions have host tests.
namespace WifiJoinLog {

// ESP-IDF wifi_err_reason_t values used here (esp_wifi_types_generic.h).
// Kept as plain numbers so host tests need no IDF headers;
// NetworkManager.cpp static_asserts them against the SDK.
constexpr uint32_t kReasonAuthExpire = 2;
constexpr uint32_t kReasonAuthLeave = 3;
constexpr uint32_t kReasonInactivity = 4;
constexpr uint32_t kReasonAssocLeave = 8;
constexpr uint32_t kReasonHandshakeTimeout4Way = 15;
constexpr uint32_t kReasonStaLeaving = 36;
constexpr uint32_t kReasonBeaconTimeout = 200;
constexpr uint32_t kReasonNoApFound = 201;
constexpr uint32_t kReasonAuthFail = 202;
constexpr uint32_t kReasonAssocFail = 203;
constexpr uint32_t kReasonHandshakeTimeout = 204;
constexpr uint32_t kReasonConnectionFail = 205;
constexpr uint32_t kReasonNoApCompatibleSecurity = 210;
constexpr uint32_t kReasonNoApAuthmodeThreshold = 211;
constexpr uint32_t kReasonNoApRssiThreshold = 212;

// Short SDK-style name, e.g. "NO_AP_FOUND"; "reason <n>" style is left to the
// caller for codes not listed (returns nullptr).
const char *reasonName(uint32_t reason);
// Plain words for the reasons a failed join usually reports, e.g. "network
// not seen"; nullptr when there is nothing useful to add.
const char *reasonHint(uint32_t reason);

// How long after Aura itself disconnects (to end a failed attempt, to restart
// the station, to switch Wi-Fi off) a "leaving" disconnect event still counts
// as Aura's own doing. The event arrives from the Wi-Fi task a moment later.
constexpr uint32_t kOwnDisconnectWindowMs = 5000;

// True when this disconnect event is the echo of Aura's own disconnect:
// a "leaving" reason (8 ASSOC_LEAVE or 36 STA_LEAVING) within the window after
// Aura asked for it. Anything else, or a leaving reason with no recent request
// (a router can send them too), stays a warning.
bool isOwnDisconnect(uint32_t reason, bool requested, uint32_t requested_at_ms, uint32_t now_ms);

// Failure reasons counted per reason code. A handful of distinct codes is all
// a join attempt ever reports; anything beyond kSlots is counted as "other".
class ReasonTally {
public:
    static constexpr size_t kSlots = 6;

    void clear();
    void add(uint32_t reason, uint16_t count = 1);
    void addAll(const ReasonTally &other);
    uint16_t total() const;
    bool empty() const { return total() == 0; }

    // "2x AUTH_EXPIRE (no answer to login), 1x NO_AP_FOUND (network not
    // seen)", most frequent first; "no reason reported" when empty. Always
    // NUL-terminated; truncates to fit.
    size_t format(char *out, size_t out_size) const;

private:
    uint32_t reasons_[kSlots] = {};
    uint16_t counts_[kSlots] = {};
    uint16_t other_ = 0;
};

// Keeps the System Log readable while the background retry (every 30 s after
// the quick retries ran out) keeps failing. The retry timing itself is not
// changed here; this only decides how loud each failure is.
class JoinStreak {
public:
    struct Limits {
        // Background failures shown as warnings before going quiet.
        uint8_t shown_failures;
        // While quiet, one summary warning this often.
        uint32_t summary_every_ms;
    };
    static constexpr Limits kDefaultLimits{3, 10UL * 60UL * 1000UL};

    enum class Show : uint8_t {
        Warn,     // a warning naming this attempt's reasons
        Quiet,    // Info only (serial / web event log), not on the screen
        Summary,  // a warning summing up the whole streak
    };

    explicit JoinStreak(Limits limits = kDefaultLimits) : limits_(limits) {}

    // Any failed join attempt (quick or background) with its reasons; the
    // streak starts at the first one.
    void noteAttemptFailed(uint32_t now_ms, const ReasonTally &reasons);
    // How loud to log a failed background attempt (call after
    // noteAttemptFailed for it).
    Show showBackgroundFailure(uint32_t now_ms);
    // Joined. Returns how many attempts had failed in the streak (0 = none)
    // and how long it lasted; the streak is cleared.
    uint16_t noteJoined(uint32_t now_ms, uint32_t &failing_for_ms);
    // Wi-Fi switched off or reconfigured: forget the streak silently.
    void clear();

    // A failure of this streak reached the System Log screen (a warning), so
    // the join that ends it is worth a warning too.
    void markShown() { shown_ = true; }
    bool shown() const { return shown_; }

    uint16_t failedAttempts() const { return attempts_; }
    uint32_t failingForMs(uint32_t now_ms) const { return attempts_ == 0 ? 0 : now_ms - first_failure_ms_; }
    const ReasonTally &reasons() const { return reasons_; }

private:
    Limits limits_;
    uint16_t attempts_ = 0;
    uint16_t background_failures_ = 0;
    uint32_t first_failure_ms_ = 0;
    uint32_t last_summary_ms_ = 0;
    bool shown_ = false;
    ReasonTally reasons_;
};

// "4 min", "1 h 5 min", "35 s".
size_t formatDuration(uint32_t ms, char *out, size_t out_size);

} // namespace WifiJoinLog
