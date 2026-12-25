// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/ChartFullScreen.h"

namespace ChartFullScreen {

bool State::arrowShown(bool enabled, bool chart_shown) {
    return enabled && chart_shown;
}

bool State::tapArrow(bool enabled, bool chart_shown, int sensor) {
    if (!arrowShown(enabled, chart_shown)) {
        full_ = false;
        return full_;
    }
    full_ = !full_;
    sensor_ = sensor;
    return full_;
}

bool State::sync(bool enabled, bool chart_shown, int sensor) {
    if (full_ && (!arrowShown(enabled, chart_shown) || sensor != sensor_)) {
        full_ = false;
    }
    return full_;
}

bool fullLayout(const Layout &normal, int32_t area_height, Layout &out) {
    const int32_t above = normal.chart.y;
    const int32_t below = normal.panel.height - (normal.chart.y + normal.chart.height);
    if (above < 0 || below < 0 || normal.chart.height <= 0) return false;
    if (area_height <= normal.panel.height) return false;
    out.panel.y = 0;
    out.panel.height = area_height;
    out.chart.y = kFullChartTop;
    out.chart.height = area_height - kFullChartTop - below;
    return true;
}

bool HiddenButtons::contains(void *button) const {
    for (size_t i = 0; i < count_; ++i) {
        if (buttons_[i] == button) return true;
    }
    return false;
}

bool HiddenButtons::add(void *button, bool was_hidden) {
    if (!button || count_ >= kMax || contains(button)) return false;
    buttons_[count_] = button;
    was_hidden_[count_] = was_hidden;
    ++count_;
    return true;
}

}  // namespace ChartFullScreen
