// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/RangeRowView.h"

#include "ui/ChartFullScreenView.h"

namespace RangeRowView {
namespace {

// Room kept between a range label and its button's border, each side.
constexpr int32_t kLabelMargin = 2;

Geometry styleGeometry(lv_obj_t *obj) {
    Geometry g;
    g.x = lv_obj_get_style_x(obj, LV_PART_MAIN);
    g.y = lv_obj_get_style_y(obj, LV_PART_MAIN);
    g.width = lv_obj_get_style_width(obj, LV_PART_MAIN);
    g.height = lv_obj_get_style_height(obj, LV_PART_MAIN);
    return g;
}

// Sets only what differs, so a redraw that changes nothing marks nothing
// dirty.
void setGeometry(lv_obj_t *obj, const Geometry &g) {
    const Geometry now = styleGeometry(obj);
    if (now.x != g.x) lv_obj_set_x(obj, g.x);
    if (now.y != g.y) lv_obj_set_y(obj, g.y);
    if (now.width != g.width) lv_obj_set_width(obj, g.width);
    if (now.height != g.height) lv_obj_set_height(obj, g.height);
}

void setFont(lv_obj_t *label, const lv_font_t *font) {
    if (font && lv_obj_get_style_text_font(label, LV_PART_MAIN) != font) {
        lv_obj_set_style_text_font(label, font, LV_PART_MAIN | LV_STATE_DEFAULT);
    }
}

// The label's width in `font` on one line: drawn at its natural size once,
// then remembered for that text and font so later redraws change nothing.
int32_t textWidth(lv_obj_t *label, size_t index, const lv_font_t *font, Saved &saved) {
    const char *text = lv_label_get_text(label);
    Saved::Measure &m = saved.measured[index];
    if (m.text == text && m.font == font) return m.width;
    setFont(label, font);
    lv_obj_update_layout(label);
    m.text = text;
    m.font = font;
    m.width = lv_obj_get_width(label);
    return m.width;
}

// The x offset from `from`'s content area to `to`'s.
void offset(lv_obj_t *from, lv_obj_t *to, int32_t &dx, int32_t &dy) {
    lv_area_t a;
    lv_area_t b;
    lv_obj_get_content_coords(from, &a);
    lv_obj_get_content_coords(to, &b);
    dx = a.x1 - b.x1;
    dy = a.y1 - b.y1;
}

} // namespace

lv_obj_t *labelOf(lv_obj_t *button) {
    if (!button || lv_obj_get_child_count(button) == 0) return nullptr;
    return lv_obj_get_child(button, 0);
}

bool Row::complete() const {
    if (!chart) return false;
    for (size_t i = 0; i < RangeRow::kMaxRangeButtons; ++i) {
        if (!ranges[i] || !labels[i]) return false;
    }
    for (size_t p = 0; p < kPairCount; ++p) {
        if (!pairs[p][0] || !pairs[p][1]) return false;
    }
    return true;
}

bool capture(const Row &row, Saved &saved) {
    if (saved.valid) return true;
    if (!row.complete()) return false;
    for (size_t i = 0; i < RangeRow::kMaxRangeButtons; ++i) {
        saved.range_x[i] = lv_obj_get_style_x(row.ranges[i], LV_PART_MAIN);
    }
    saved.range_width = lv_obj_get_style_width(row.ranges[0], LV_PART_MAIN);
    for (size_t p = 0; p < kPairCount; ++p) {
        for (size_t i = 0; i < 2; ++i) saved.pairs[p][i] = styleGeometry(row.pairs[p][i]);
    }
    saved.valid = true;
    return true;
}

void restore(const Row &row, const Saved &saved, const Fonts &fonts) {
    if (!saved.valid || !row.complete()) return;
    for (size_t i = 0; i < RangeRow::kMaxRangeButtons; ++i) {
        Geometry g = styleGeometry(row.ranges[i]);
        g.x = saved.range_x[i];
        g.width = saved.range_width;
        setGeometry(row.ranges[i], g);
        setFont(row.labels[i], fonts.large);
    }
    for (size_t p = 0; p < kPairCount; ++p) {
        for (size_t i = 0; i < 2; ++i) setGeometry(row.pairs[p][i], saved.pairs[p][i]);
    }
}

bool apply(const Row &row, Saved &saved, size_t range_count, Pair pair, bool arrow, const Fonts &fonts) {
    if (!saved.valid || !row.complete() || range_count == 0 || range_count > RangeRow::kMaxRangeButtons) {
        return false;
    }
    lv_obj_t *panel = lv_obj_get_parent(row.chart);
    lv_obj_update_layout(panel);
    RangeRow::Input in;
    in.left = lv_obj_get_x(row.chart);
    in.right = in.left + lv_obj_get_width(row.chart);
    in.range_count = range_count;
    for (size_t i = 0; i < range_count; ++i) in.range_x[i] = saved.range_x[i];
    in.range_width = saved.range_width;
    in.pair = true;
    in.arrow = arrow;
    in.arrow_width = ChartFullScreenView::kArrowSize;
    RangeRow::Output out;
    if (!RangeRow::place(in, out)) return false;

    for (size_t i = 0; i < RangeRow::kMaxRangeButtons; ++i) {
        Geometry g = styleGeometry(row.ranges[i]);
        const bool placed = i < range_count;
        g.x = placed ? out.range_x[i] : saved.range_x[i];
        g.width = placed ? out.range_width : saved.range_width;
        setGeometry(row.ranges[i], g);
        const int32_t border = lv_obj_get_style_border_width(row.ranges[i], LV_PART_MAIN);
        const int32_t inside = g.width - 2 * (border + kLabelMargin);
        const bool fits = textWidth(row.labels[i], i, fonts.large, saved) <= inside;
        setFont(row.labels[i], fits ? fonts.large : fonts.small);
    }

    const size_t on_row = static_cast<size_t>(pair);
    for (size_t p = 0; p < kPairCount; ++p) {
        if (p == on_row) continue;
        for (size_t i = 0; i < 2; ++i) setGeometry(row.pairs[p][i], saved.pairs[p][i]);
    }
    // In the pair's own parent: across from the panel, at the RH/AH page's
    // pair height and y (as that page draws it).
    lv_obj_t *const *buttons = row.pairs[on_row];
    int32_t dx = 0;
    int32_t dy = 0;
    offset(panel, lv_obj_get_parent(buttons[0]), dx, dy);
    int32_t rh_dx = 0;
    int32_t rh_dy = 0;
    const size_t rh_ah = static_cast<size_t>(Pair::RhAh);
    offset(lv_obj_get_parent(row.pairs[rh_ah][0]), lv_obj_get_parent(buttons[0]), rh_dx, rh_dy);
    for (size_t i = 0; i < 2; ++i) {
        Geometry g;
        g.x = out.pair_x[i] + dx;
        g.y = saved.pairs[rh_ah][i].y + rh_dy;
        g.width = out.pair_width;
        g.height = saved.pairs[rh_ah][i].height;
        setGeometry(buttons[i], g);
    }
    return true;
}

} // namespace RangeRowView
