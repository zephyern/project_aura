// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/StorageStatusMessage.h"

#include <stdio.h>

#include "core/LocalDate.h"
#include "modules/QuarterHourRow.h"
#include "ui/UiStrings.h"

namespace StorageStatusMessage {

namespace {

using UiStrings::TextId;
using TextFn = const char *(*)(TextId);

void copyText(Message &out, TextFn text, TextId id) {
    // Every translation fits the buffer (test_storage_status_message checks all).
    snprintf(out.text, sizeof(out.text), "%s", text(id));
}

Message buildWith(const StorageHealth::Status &status, time_t now, TextFn text) {
    Message out;
    out.kind = status.kind;
    switch (status.kind) {
        case StorageHealth::Kind::Off:
        case StorageHealth::Kind::Ok:
            return out;
        case StorageHealth::Kind::NoCard:
            copyText(out, text, TextId::MsgStorageNoCard);
            break;
        case StorageHealth::Kind::LowSpace:
            snprintf(out.text, sizeof(out.text), text(TextId::MsgStorageDaysLeftFormat),
                     static_cast<unsigned>(status.days_left));
            break;
        case StorageHealth::Kind::Full:
            copyText(out, text, TextId::MsgStorageFullDeleting);
            break;
        case StorageHealth::Kind::RecordingStopped:
            copyText(out, text, TextId::MsgStorageFullStopped);
            break;
        case StorageHealth::Kind::ClockBehind:
            copyText(out, text, TextId::MsgStorageClockBehind);
            break;
        case StorageHealth::Kind::WriteError:
            copyText(out, text, TextId::MsgStorageWriteError);
            break;
        case StorageHealth::Kind::RowsLost: {
            // From the start of the earliest lost quarter to the end of the latest.
            char from[kLostTimeCapacity];
            char to[kLostTimeCapacity];
            formatLostTime(status.lost_first_epoch, now, from, sizeof(from));
            formatLostTime(status.lost_last_epoch + QuarterHourRow::kQuarterSeconds, now, to, sizeof(to));
            snprintf(out.text, sizeof(out.text), text(TextId::MsgStorageRowsLostFormat), from, to);
            break;
        }
        case StorageHealth::Kind::OldFormat:
            snprintf(out.text, sizeof(out.text), text(TextId::MsgStorageOldFormatFormat), status.old_format_path);
            break;
    }
    out.shown = true;
    return out;
}

} // namespace

void formatLostTime(uint32_t epoch, time_t now, char *out, size_t len) {
    if (!out || len == 0) return;
    tm when = {};
    tm today = {};
    if (!LocalDate::localtimeInto(static_cast<time_t>(epoch), when)) {
        snprintf(out, len, "%s", UiStrings::englishText(TextId::TimeMissing));
        return;
    }
    if (LocalDate::localtimeInto(now, today) && today.tm_year == when.tm_year && today.tm_yday == when.tm_yday) {
        snprintf(out, len, "%02d:%02d", when.tm_hour, when.tm_min);
    } else {
        snprintf(out, len, "%02d-%02d %02d:%02d", when.tm_mon + 1, when.tm_mday, when.tm_hour, when.tm_min);
    }
}

Message build(const StorageHealth::Status &status, time_t now) { return buildWith(status, now, &UiStrings::text); }

Message buildEnglish(const StorageHealth::Status &status, time_t now) {
    return buildWith(status, now, &UiStrings::englishText);
}

} // namespace StorageStatusMessage
