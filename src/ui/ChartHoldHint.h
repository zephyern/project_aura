// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdint.h>

// The "Hold chart to compare" hint on the sensor charts (docs/CHARTS_HISTORY.md).
// A tap on a sensor chart shows it while the multi-sensor chart is on; it hides
// by itself kShowMs after the last tap, when the switch goes off, or when a
// hold opens the multi-sensor chart. The screen code turns each Action into
// showing or hiding its label.
namespace ChartHoldHint {

// How long the hint stays after a tap (our pick, Dec 24, 2026).
constexpr uint32_t kShowMs = 3000;

enum class Action : uint8_t { None, Show, Hide };

class Hint {
public:
    // A tap on a sensor chart. Every tap restarts the timer.
    Action tap(bool multi_enabled, uint32_t now_ms);
    // Called from the render loop; hides the hint once its time is up or the
    // multi-sensor chart was switched off. Safe across millis() wrap-around.
    Action tick(bool multi_enabled, uint32_t now_ms);
    // A hold opened the multi-sensor chart, or the chart screen was left.
    Action dismiss();
    bool shown() const { return shown_; }

private:
    bool shown_ = false;
    uint32_t shown_at_ms_ = 0;
};

} // namespace ChartHoldHint
