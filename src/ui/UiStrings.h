// SPDX-FileCopyrightText: 2025-2026 Volodymyr Papush (21CNCStudio)
// SPDX-License-Identifier: GPL-3.0-or-later
// GPL-3.0-or-later: https://www.gnu.org/licenses/gpl-3.0.html
// Want to use this code in a commercial product while keeping modifications proprietary?
// Purchase a Commercial License: see COMMERCIAL_LICENSE_SUMMARY.md

#pragma once

#include <stddef.h>
#include <stdint.h>
#include "config/AppConfig.h"

namespace UiStrings {

using Language = Config::Language;

// Buffer for LabelAboutTextFormat with the version filled in. UiStrings.cpp
// fails to compile if any language's text with the longest version won't fit.
constexpr size_t kAboutTextSize = 256;

enum class TextId : uint16_t {
#define UI_STR_ID(name) name,
#include "ui/strings/UiStrings.keys.inc"
#undef UI_STR_ID
    Count
};

void setLanguage(Language lang);
Language language();
const char *text(TextId id);
// The English text whatever the device language: the web dashboard, which is
// English only, shows the device's own messages with it.
const char *englishText(TextId id);

} // namespace UiStrings
