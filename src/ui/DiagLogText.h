// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// The text of the device's System Log card: one line per warning or error,
// "W Weather  weather check failed: no_memory (clock set; ...)".
//
// The whole message is kept (Logger keeps up to 191 characters); the card's
// label wraps it, so a long reason is read in full on the device instead of
// being cut at 54 characters (UiController::update_diag_log_ui).

#include <stddef.h>

namespace DiagLogText {

// Logger::RecentEntry::message holds 191 characters plus the terminator.
constexpr size_t kMessageMaxChars = 191;
// Level, the 8-character tag, two spaces and the message.
constexpr size_t kLineCapacity = kMessageMaxChars + 16;
// 17 full lines (UI_DIAG_LOG_MAX_LINES) and their newlines.
constexpr size_t kTextCapacity = 17 * (kLineCapacity + 1);

// Copies `src` into `dst` with tabs and newlines turned into spaces and runs
// of spaces folded into one; "..." marks a message longer than dst holds.
void compactMessage(const char *src, char *dst, size_t dst_size);

// Appends one line to `text` (after a newline when not first). False when it
// does not fit; `text` is then unchanged.
bool appendLine(char *text, size_t text_capacity, size_t &used, char level_char, const char *tag,
                const char *message);

}  // namespace DiagLogText
