// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stddef.h>
#include <stdint.h>

#include <initializer_list>

#include <lvgl.h>

#include "ui/ChartHeaderTitle.h"

// The LVGL side of the sensor page's top-bar title (ui/ChartHeaderTitle.h):
// the room between the sensor's value and the buttons on the right, the ‹ ›
// arrows at its two ends, and the title measured in each form and placed in
// the first that fits, so it never scrolls. Kept apart from UiController so
// the render check (tools/tests/lvgl9_ui) draws the same layout the device
// does.
namespace ChartHeaderView {

// Space between the title's room and what is either side of it.
constexpr int32_t kGap = 8;

// A horizontal stretch of the top bar, in the top bar's coordinates.
struct Span {
    int32_t left = 0;
    int32_t right = 0;
    int32_t width() const { return right - left; }
};

// The room between the right edge of the rightmost shown object in `before`
// plus kGap (or kGap from the bar's left end when none shows) and the left
// edge of the leftmost shown object in `after` minus kGap (or kGap from the
// bar's right end). All of them are children of `top_bar`. False when that
// leaves no room.
bool room(lv_obj_t *top_bar, std::initializer_list<lv_obj_t *> before, std::initializer_list<lv_obj_t *> after,
          Span &out);

// Puts `prev` at the left end of `span` and `next` at its right end, each at
// its own y, and returns the room between them. Their visibility is not
// touched: the room stays the same whether or not they show, so the title
// does not jump as the arrows come and go.
Span placeArrows(lv_obj_t *prev, lv_obj_t *next, const Span &span);

// The two fonts the title may use: the top bar's 18 px font and the 14 px
// font of the same language.
struct Fonts {
    const lv_font_t *large = nullptr;
    const lv_font_t *small = nullptr;
};

// Sets `label` (a child of the top bar) to `text` in the first form that
// fits `span` (ChartHeaderTitle::choose), centred in `span` and vertically
// centred in the top bar, and returns that form in `form`. False when no
// form fits: the label then shows the two-line form cut off with "...", so
// the caller can log it.
bool place(lv_obj_t *label, const Span &span, const Fonts &fonts, const ChartHeaderTitle::Text &text,
           ChartHeaderTitle::Form &form);

} // namespace ChartHeaderView
