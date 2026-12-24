// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <lvgl.h>

// The two gestures on a sensor chart (docs/CHARTS_HISTORY.md): a hold opens
// the multi-sensor chart, a tap shows the "Hold chart to compare" hint.
// LVGL also sends CLICKED when a long press is released, but SHORT_CLICKED
// only when no long press came first, so a hold never counts as a tap.
// tools/tests/lvgl9_ui/chart_gesture_check.cpp drives both on a real chart.
namespace ChartGestures {

constexpr lv_event_code_t kHoldEvent = LV_EVENT_LONG_PRESSED;
constexpr lv_event_code_t kTapEvent = LV_EVENT_SHORT_CLICKED;

} // namespace ChartGestures
