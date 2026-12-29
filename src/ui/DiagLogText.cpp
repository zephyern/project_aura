// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/DiagLogText.h"

#include <stdio.h>
#include <string.h>

namespace DiagLogText {

void compactMessage(const char *src, char *dst, size_t dst_size) {
    if (!dst || dst_size == 0) {
        return;
    }
    dst[0] = '\0';
    if (!src || src[0] == '\0') {
        return;
    }

    size_t out = 0;
    bool last_space = false;
    while (*src && out + 1 < dst_size) {
        char c = *src++;
        if (c == '\r' || c == '\n' || c == '\t') {
            c = ' ';
        }
        if (c == ' ') {
            if (out == 0 || last_space) {
                continue;
            }
            last_space = true;
        } else {
            last_space = false;
        }
        dst[out++] = c;
    }

    while (out > 0 && dst[out - 1] == ' ') {
        --out;
    }
    dst[out] = '\0';

    if (*src && dst_size > 4) {
        dst[dst_size - 4] = '.';
        dst[dst_size - 3] = '.';
        dst[dst_size - 2] = '.';
        dst[dst_size - 1] = '\0';
    }
}

bool appendLine(char *text, size_t text_capacity, size_t &used, char level_char, const char *tag,
                const char *message) {
    if (!text || text_capacity == 0 || used >= text_capacity) {
        return false;
    }

    char compact[kMessageMaxChars + 1];
    compactMessage(message, compact, sizeof(compact));

    char line[kLineCapacity];
    const int written = snprintf(line, sizeof(line), "%c %-8.8s %s", level_char,
                                 (tag && tag[0] != '\0') ? tag : "SYSTEM", compact[0] ? compact : "Event");
    if (written <= 0) {
        return false;
    }

    const size_t line_len = strnlen(line, sizeof(line));
    const size_t needed = line_len + (used > 0 ? 1 : 0);
    if (needed >= (text_capacity - used)) {
        return false;
    }
    if (used > 0) {
        text[used++] = '\n';
    }
    memcpy(text + used, line, line_len);
    used += line_len;
    text[used] = '\0';
    return true;
}

}  // namespace DiagLogText
