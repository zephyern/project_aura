// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stddef.h>
#include <stdint.h>

// The text in a sensor page's top bar while it shows a chart
// (docs/CHARTS_HISTORY.md, "Top bar title"), and which of three forms it is
// drawn in so it fits the room it has without scrolling. Kept apart from
// LVGL so the host tests check it; ui/ChartHeaderView.h measures and places.
//
// Two titles:
// - Period: on the normal page, between the ‹ › arrows, a Month or Year
//   window ("Nov 30 – Dec 29").
// - Full screen: the sensor, the range and the period when it has one
//   ("CO2 | Month | Nov 30 – Dec 29", "CO2 | 24h"), after the dot and the
//   value, which stay in full screen.
namespace ChartHeaderTitle {

// Between the full-screen title's parts. The UI fonts have no middle dot
// (tools/generate_ui_font_subset.py), and the period already uses the dash.
constexpr const char *kPartSeparator = " | ";

// The forms, in the order they are tried: the top bar's 18 px font on one
// line, the 14 px font on one line, the 14 px font on two lines.
enum class Form : uint8_t { Large, Small, SmallTwoLines };
constexpr size_t kFormCount = 3;

// The first form, in Form order, whose width fits in `room`. widths[i] is
// the text's width in form i (two lines: the wider line). False when none
// fits or `room` is not positive.
bool choose(const int32_t (&widths)[kFormCount], int32_t room, Form &out);

// A title as one line and as two lines.
constexpr size_t kTextCapacity = 128;
struct Text {
    char one_line[kTextCapacity] = {};
    char two_lines[kTextCapacity] = {};
};

// A title of one text, the same on one line and on two (the period title
// before the clock is set: the range's name). False for a null or empty
// text or when it does not fit.
bool plainText(const char *text, Text &out);

// The period title from its first and last day (ChartPeriod::formatWindowEnds):
// "Nov 30 – Dec 29", and "Nov 30 –" over "Dec 29". False for a null or
// empty end or when it does not fit.
bool periodText(const char *from, const char *to, Text &out);

// The full-screen title: "name | range | period", two lines "name | range"
// over "period". Without a period (`period` null or empty): "name | range",
// two lines "name" over "range". False for a null or empty name or range,
// or when it does not fit.
bool fullText(const char *name, const char *range, const char *period, Text &out);

} // namespace ChartHeaderTitle
