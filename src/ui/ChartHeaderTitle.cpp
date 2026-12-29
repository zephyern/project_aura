// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/ChartHeaderTitle.h"

#include <stdio.h>

#include "ui/ChartPeriod.h"

namespace ChartHeaderTitle {
namespace {

bool present(const char *text) { return text && text[0] != '\0'; }

bool fits(int written, size_t len) { return written > 0 && static_cast<size_t>(written) < len; }

} // namespace

bool choose(const int32_t (&widths)[kFormCount], int32_t room, Form &out) {
    if (room <= 0) return false;
    for (size_t i = 0; i < kFormCount; ++i) {
        if (widths[i] > 0 && widths[i] <= room) {
            out = static_cast<Form>(i);
            return true;
        }
    }
    return false;
}

bool plainText(const char *text, Text &out) {
    if (!present(text)) return false;
    return fits(snprintf(out.one_line, sizeof(out.one_line), "%s", text), sizeof(out.one_line)) &&
           fits(snprintf(out.two_lines, sizeof(out.two_lines), "%s", text), sizeof(out.two_lines));
}

bool periodText(const char *from, const char *to, Text &out) {
    if (!present(from) || !present(to)) return false;
    const char *dash = ChartPeriod::kTitleDash;
    return fits(snprintf(out.one_line, sizeof(out.one_line), "%s %s %s", from, dash, to), sizeof(out.one_line)) &&
           fits(snprintf(out.two_lines, sizeof(out.two_lines), "%s %s\n%s", from, dash, to), sizeof(out.two_lines));
}

bool fullText(const char *name, const char *range, const char *period, Text &out) {
    if (!present(name) || !present(range)) return false;
    const char *sep = kPartSeparator;
    if (!present(period)) {
        return fits(snprintf(out.one_line, sizeof(out.one_line), "%s%s%s", name, sep, range),
                    sizeof(out.one_line)) &&
               fits(snprintf(out.two_lines, sizeof(out.two_lines), "%s\n%s", name, range), sizeof(out.two_lines));
    }
    return fits(snprintf(out.one_line, sizeof(out.one_line), "%s%s%s%s%s", name, sep, range, sep, period),
                sizeof(out.one_line)) &&
           fits(snprintf(out.two_lines, sizeof(out.two_lines), "%s%s%s\n%s", name, sep, range, period),
                sizeof(out.two_lines));
}

} // namespace ChartHeaderTitle
