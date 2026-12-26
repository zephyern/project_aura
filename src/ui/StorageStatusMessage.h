// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stddef.h>
#include <stdint.h>
#include <time.h>

#include "modules/StorageHealth.h"

// The alert-bar line for the long-term history storage status
// (docs/LONG_HISTORY.md, "Alert-bar messages"). It sits next to the sensor
// messages of StatusMessages and is rotated with them by UiController; it
// carries no severity, so it never colours the header or wakes the backlight.
// The web page's SD history panel shows the same line in English.
namespace StorageStatusMessage {

constexpr size_t kTextCapacity = 96;
// "MM-DD HH:MM" and its terminator, with room for any int the format could print.
constexpr size_t kLostTimeCapacity = 32;

struct Message {
    bool shown = false; // false for Off and Ok: nothing to say
    StorageHealth::Kind kind = StorageHealth::Kind::Off;
    char text[kTextCapacity] = {};
};

// Text in the active UI language (UiStrings::setLanguage). `now` decides
// whether the lost span of RowsLost is printed with its dates.
Message build(const StorageHealth::Status &status, time_t now);
// The same text in English, for the web page (English only).
Message buildEnglish(const StorageHealth::Status &status, time_t now);

// A RowsLost time in local time: "HH:MM" on the local day of `now`,
// "MM-DD HH:MM" on any other day.
void formatLostTime(uint32_t epoch, time_t now, char *out, size_t len);

} // namespace StorageStatusMessage
