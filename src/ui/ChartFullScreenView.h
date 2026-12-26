// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stddef.h>

#include <lvgl.h>

#include "ui/ChartFullScreen.h"

// The LVGL side of the full-screen sensor chart (ui/ChartFullScreen.h): the
// arrow button, moving a chart's panel into a full-screen host under the
// page's top bar, and hiding every other button on the page while it is
// there. Kept apart from UiController so the render check
// (tools/tests/lvgl9_ui) draws the same layout the device does.
namespace ChartFullScreenView {

// Arrow button size and place on the normal page: the right end of the
// range-button row, level with the range buttons, its right edge on the
// chart's right edge.
constexpr int32_t kArrowSize = 43;
constexpr int32_t kArrowTop = 9;

// In full screen the range buttons are hidden and the arrow moves into the
// top bar, its right edge on the back button's right edge and as tall as the
// back button, which is hidden.
constexpr int32_t kTopBarArrowWidth = 43;

// The top bar's buttons hidden in full screen: back, chart/text, the two
// period arrows and pressure's altitude button.
constexpr size_t kTopBarButtons = 5;

// Creates the arrow button in `panel`, styled like the range buttons, with
// the expand icon. `colour` is the icon's colour.
lv_obj_t *createArrow(lv_obj_t *panel, lv_obj_t *chart, lv_color_t colour);

// Places an existing arrow (charts share one arrow) and draws its icon.
// Not `full`: in `panel` at the right end of the range row, pointing out.
// `full`: in the top bar (the back button's parent) at the back button's
// right end, pointing in.
void placeArrow(lv_obj_t *arrow, lv_obj_t *panel, lv_obj_t *chart, lv_obj_t *back_button, bool full,
                lv_color_t colour);

// The full-screen host: a page-sized box from the bottom of `top_bar` to the
// bottom of `page`, with the page's background, hidden until used.
lv_obj_t *createHost(lv_obj_t *page, lv_obj_t *top_bar);

// Where a panel was before it moved, and the buttons hidden, to put back.
struct Saved {
    lv_obj_t *panel = nullptr;
    lv_obj_t *chart = nullptr;
    lv_obj_t *parent = nullptr;
    int32_t index = 0;
    ChartFullScreen::Layout normal;
    ChartFullScreen::HiddenButtons buttons;
};

// Moves `panel` (holding `chart`) into `host` at the full-screen layout,
// shows the host and hides the panel's range buttons (its checkable
// children) and `top_bar_buttons` (null entries are skipped), remembering
// whether each was hidden. Anything but Entered leaves nothing moved or
// hidden: LayoutDoesNotFit when ChartFullScreen::fullLayout refuses,
// TooManyButtons when there are more buttons than
// ChartFullScreen::HiddenButtons holds.
enum class Enter { Entered, LayoutDoesNotFit, TooManyButtons };
Enter enter(lv_obj_t *host, lv_obj_t *panel, lv_obj_t *chart, lv_obj_t *const (&top_bar_buttons)[kTopBarButtons],
            Saved &saved);

// Hides the saved buttons again. Screen code that shows them by its own
// rules (range switches, altitude, period arrows) runs on every redraw, so
// the full-screen redraw calls this after it.
void hideButtons(const Saved &saved);

// Puts the panel back where `saved` says, gives every hidden button back the
// visibility it had when full screen started, and hides the host. Clears
// `saved`.
void leave(lv_obj_t *host, Saved &saved);

}  // namespace ChartFullScreenView
