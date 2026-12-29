// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stddef.h>
#include <stdint.h>

#include <lvgl.h>

#include "ui/RangeRow.h"

// The LVGL side of the humidity chart's range row (ui/RangeRow.h): the RH
// panel's range buttons, the page pair (AH | RH, or MR | DP) and the room for
// the full-screen arrow. Kept apart from UiController so the render check
// (tools/tests/lvgl9_ui) lays the row out with the device's own code.
namespace RangeRowView {

// Which page pair is on the row.
enum class Pair : uint8_t { RhAh, MrDp };
constexpr size_t kPairCount = 2;

struct Row {
    // The RH panel's chart; its left and right edges are the row's ends.
    lv_obj_t *chart = nullptr;
    // 1h, 3h, 24h, Month, Year, All, and their labels.
    lv_obj_t *ranges[RangeRow::kMaxRangeButtons] = {};
    lv_obj_t *labels[RangeRow::kMaxRangeButtons] = {};
    // Left to right: {AH, RH} and {MR, DP}.
    lv_obj_t *pairs[kPairCount][2] = {};
    bool complete() const;
};

struct Geometry {
    int32_t x = 0;
    int32_t y = 0;
    int32_t width = 0;
    int32_t height = 0;
};

// Every button's generated place, read once before anything moves.
struct Saved {
    bool valid = false;
    int32_t range_x[RangeRow::kMaxRangeButtons] = {};
    int32_t range_width = 0;
    Geometry pairs[kPairCount][2];
    // Each range label's one-line width in a font, kept by apply.
    struct Measure {
        const char *text = nullptr;
        const lv_font_t *font = nullptr;
        int32_t width = 0;
    };
    Measure measured[RangeRow::kMaxRangeButtons];
};

// The range labels' fonts: the 18 px one they are generated with, and the
// 14 px one of the same language for a label too wide for a narrowed button.
struct Fonts {
    const lv_font_t *large = nullptr;
    const lv_font_t *small = nullptr;
};

// A range button's label: its first child (the 1h/3h/24h labels have no
// name of their own in the generated screens). nullptr for none.
lv_obj_t *labelOf(lv_obj_t *button);

// Reads the generated places into `saved` unless it already holds them.
// False when an object is missing. A rebuilt screen needs a fresh Saved.
bool capture(const Row &row, Saved &saved);

// Every button back at its generated place, the range labels in the large
// font: the text pages.
void restore(const Row &row, const Saved &saved, const Fonts &fonts);

// The chart row: the first `range_count` range buttons, `pair` on the row
// (the other pair at its generated place), the full-screen arrow's room
// (ChartFullScreenView::kArrowSize) kept at the right end when `arrow`. A
// range label wider than its button's inside (less 2 px a side) gets the
// small font. Only geometry that changed is set. False (nothing moved) when
// RangeRow::place refuses.
bool apply(const Row &row, Saved &saved, size_t range_count, Pair pair, bool arrow, const Fonts &fonts);

} // namespace RangeRowView
