// SPDX-FileCopyrightText: 2025-2026 Volodymyr Papush (21CNCStudio)
// SPDX-License-Identifier: GPL-3.0-or-later
// GPL-3.0-or-later: https://www.gnu.org/licenses/gpl-3.0.html
// Want to use this code in a commercial product while keeping modifications proprietary?
// Purchase a Commercial License: see COMMERCIAL_LICENSE_SUMMARY.md

#pragma once

#include <stddef.h>

namespace AppVersion {

// Longest displayVersion() any build may have, without the terminating NUL:
// the longest the About card shows in two lines (tools/tests/lvgl9_ui checks
// it), e.g. a fork branch build 1.2.1- + a 24-character branch name +
// -d8e85f4-7-dual-i2c.
// AppVersion.cpp fails to compile if this build's text is longer, so a buffer
// sized from these constants can never cut the version short.
constexpr size_t kDisplayVersionMaxLength = 49;
// "v" + displayVersion() + NUL, the form the boot and diagnostics screens show.
constexpr size_t kVersionLabelSize = 1 + kDisplayVersionMaxLength + 1;

bool isStableRelease();
const char *shortVersion();
const char *buildId();
const char *hardwareProfile();
const char *hardwareTarget();
const char *firmwareFlavor();
const char *fullVersion();
const char *displayVersion();

} // namespace AppVersion
