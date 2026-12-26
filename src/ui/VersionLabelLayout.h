// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// Fits the three labels that show the firmware version (boot logo, boot
// diagnostics, Settings > About) to any version up to
// AppVersion::kDisplayVersionMaxLength characters, such as a test build's
// 1.2.1-<branch>-<commit>-7-dual-i2c. Call once after create_screens().
// Both screen sizes use the same 800x480 layout.
namespace VersionLabelLayout {

// Boot logo: the label spans this much of the 800 px screen, centred, so the
// longest version stays on one line.
constexpr int kBootLabelWidth = 700;
// Boot diagnostics: the App: value ends this far left of the Sensors column
// (x 531); a longer version scrolls instead of running into it.
constexpr int kDiagLabelRight = 521;
// About card (500 x 343 px): the text spans more of the card, starts higher
// with tighter lines, and the QR code sits at the card's bottom edge, so the
// longest version (two lines) plus the longest language's licence line (Polish
// wraps onto two) still ends above the QR code.
constexpr int kAboutTextX = 12;
constexpr int kAboutTextWidth = 476;
constexpr int kAboutTextY = 8;
constexpr int kAboutLineSpace = 2;
constexpr int kAboutQrY = 170;

void apply();

} // namespace VersionLabelLayout
