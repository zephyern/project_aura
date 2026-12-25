// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <lvgl.h>

#include "ui/ChartFullScreen.h"

// The LVGL side of the full-screen sensor chart (ui/ChartFullScreen.h): the
// arrow button, and moving a chart's panel into a full-screen host under the
// page's top bar and back. Kept apart from UiController so the render check
// (tools/tests/lvgl9_ui) draws the same layout the device does.
namespace ChartFullScreenView {

// Arrow button size and place: the right end of the range-button row, level
// with the range buttons, its right edge on the chart's right edge.
constexpr int32_t kArrowSize = 43;
constexpr int32_t kArrowTop = 9;

// Creates the arrow button in `panel`, styled like the range buttons, with
// the expand icon. `colour` is the icon's colour.
lv_obj_t *createArrow(lv_obj_t *panel, lv_obj_t *chart, lv_color_t colour);

// Moves an existing arrow into `panel` (charts share one arrow), places it
// at the right end of the range row and draws the icon for `full`
// (four corners pointing in) or not (pointing out).
void placeArrow(lv_obj_t *arrow, lv_obj_t *panel, lv_obj_t *chart, bool full, lv_color_t colour);

// The full-screen host: a page-sized box from the bottom of `top_bar` to the
// bottom of `page`, with the page's background, hidden until used.
lv_obj_t *createHost(lv_obj_t *page, lv_obj_t *top_bar);

// Where a panel was before it moved, to put it back.
struct Saved {
    lv_obj_t *panel = nullptr;
    lv_obj_t *chart = nullptr;
    lv_obj_t *parent = nullptr;
    int32_t index = 0;
    ChartFullScreen::Layout normal;
};

// Moves `panel` (holding `chart`) into `host` at the full-screen layout and
// shows the host. False, with nothing moved, when the layout does not fit
// (ChartFullScreen::fullLayout).
bool enter(lv_obj_t *host, lv_obj_t *panel, lv_obj_t *chart, Saved &saved);

// Puts the panel back where `saved` says and hides the host. Clears `saved`.
void leave(lv_obj_t *host, Saved &saved);

}  // namespace ChartFullScreenView
