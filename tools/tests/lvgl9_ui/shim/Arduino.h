// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

// The render check builds LongChartSeries, whose history row header includes
// Arduino.h. The host tests' stand-in is used; it sits here alone because
// test/mocks also holds an lvgl.h stand-in that must not hide the real LVGL.
#pragma once
#include "../../../../test/mocks/Arduino.h"
