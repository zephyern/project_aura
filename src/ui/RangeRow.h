// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stddef.h>
#include <stdint.h>

// The range-button row of the humidity chart (docs/CHARTS_HISTORY.md, "The
// humidity row"). The RH chart panel is shared by the RH, AH, MR and DP pages,
// and those pages keep a pair of page buttons (AH | RH, or MR | DP) at the
// right end of the same row. With long-term history on, the row holds six
// range buttons (1h ... All); with the full-screen arrow on, the arrow takes
// its right end too. Generated positions put the pair on top of All and the
// arrow on top of RH/DP, so the row is laid out here instead: the arrow at
// the right end, the pair to its left, and the range buttons from the left.
//
// Pure arithmetic in one coordinate frame (the chart panel's), so it can be
// tested on the host; ui/RangeRowView.h applies it to the LVGL objects.
namespace RangeRow {

constexpr size_t kMaxRangeButtons = 6;

// Space between groups (range buttons | pair | arrow), and between range
// buttons once they have to be narrower than generated. Our picks.
constexpr int32_t kGroupGap = 12;
constexpr int32_t kTightRangeGap = 8;
// A range button never gets narrower than this; below it the row does not
// fit (it does: six of them at the narrowest case are 87 px).
constexpr int32_t kMinRangeWidth = 64;

// The pair's two sizes, tried in order: the generated one (74 px apart by
// 24 px, as the RH/AH page draws it), then a narrower one when the range
// buttons would otherwise have to shrink. The pair's labels are two letters.
struct PairSize {
    int32_t width;
    int32_t gap;
};
constexpr PairSize kPairSizes[] = {{74, 24}, {60, 10}};
constexpr size_t kPairSizeCount = sizeof(kPairSizes) / sizeof(kPairSizes[0]);

struct Input {
    // The row's two ends (the chart's left and right edges).
    int32_t left = 0;
    int32_t right = 0;
    // The range buttons shown, left to right, at their generated x and
    // width (all the same width).
    size_t range_count = 0;
    int32_t range_x[kMaxRangeButtons] = {};
    int32_t range_width = 0;
    // The pair on this row, and the full-screen arrow at the right end.
    bool pair = false;
    bool arrow = false;
    int32_t arrow_width = 0;
};

struct Output {
    int32_t range_x[kMaxRangeButtons] = {};
    int32_t range_width = 0;
    // True when the range buttons are at their generated places.
    bool range_generated = true;
    // Left to right (AH, RH or MR, DP).
    int32_t pair_x[2] = {};
    int32_t pair_width = 0;
};

// Lays the row out. The range buttons keep their generated places when they
// end at least kGroupGap before the pair (or the arrow); otherwise they share
// the room evenly kTightRangeGap apart, with the narrower pair. False (out
// left unchanged) for no range buttons, more than kMaxRangeButtons, or a row
// so short a range button would be under kMinRangeWidth.
bool place(const Input &in, Output &out);

} // namespace RangeRow
