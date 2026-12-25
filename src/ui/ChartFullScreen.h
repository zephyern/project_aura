// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stdint.h>

// Full-screen sensor chart (docs/CHARTS_HISTORY.md, "Full-screen chart"),
// behind the charts.fullscreen_enabled switch (off by default). With the
// switch on, a sensor page showing its chart gets an arrow button on the
// chart; a tap grows the chart's panel to everything under the top bar and
// hides the sensor's name, value, unit, dot and text; another tap puts it
// back. Leaving the page, changing sensor, switching the page to text or
// turning the switch off puts it back too. The screen code asks this state
// what to show and moves the panel by Layout.
namespace ChartFullScreen {

class State {
public:
    // Whether the arrow button shows: the switch is on and the page shows its chart.
    static bool arrowShown(bool enabled, bool chart_shown);

    // The arrow was tapped on the page of `sensor`. Returns whether the chart
    // is full screen afterwards.
    bool tapArrow(bool enabled, bool chart_shown, int sensor);

    // The page was redrawn for `sensor`. Ends full screen when the switch is
    // off, the page shows text, or the sensor is not the one it was opened
    // on. Returns whether the chart is full screen afterwards.
    bool sync(bool enabled, bool chart_shown, int sensor);

    // The sensor page was left.
    void leavePage() { full_ = false; }

    bool full() const { return full_; }

private:
    bool full_ = false;
    int sensor_ = 0;
};

// Where a chart's panel and chart sit, in the coordinates of the panel's
// parent (the panel) and of the panel (the chart). Only y and height change:
// the panel keeps its width and x, and the chart keeps its x, width and its
// distance from the panel's top (the range buttons above it) and bottom
// (the time labels under it).
struct Box {
    int32_t y = 0;
    int32_t height = 0;
};

struct Layout {
    Box panel;
    Box chart;
};

// `normal` is the panel and chart as the screen layout made them; `area` is
// the free height under the top bar. False when the normal layout does not
// fit inside itself (the chart pokes out of its panel) or the area is not
// taller than the panel, so the chart could not grow.
bool fullLayout(const Layout &normal, int32_t area_height, Layout &out);

}  // namespace ChartFullScreen
