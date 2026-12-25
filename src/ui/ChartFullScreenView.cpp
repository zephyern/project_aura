// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/ChartFullScreenView.h"

#include "ui/styles.h"

namespace ChartFullScreenView {

namespace {

// The icon: four corner marks in a kIcon x kIcon square, pointing out
// (expand) or in (collapse). Three points per corner.
constexpr int32_t kIcon = 19;
constexpr int32_t kArm = 6;
constexpr uint32_t kCorners = 4;

const lv_point_precise_t kExpand[kCorners][3] = {
    {{0, kArm}, {0, 0}, {kArm, 0}},
    {{kIcon - kArm, 0}, {kIcon, 0}, {kIcon, kArm}},
    {{0, kIcon - kArm}, {0, kIcon}, {kArm, kIcon}},
    {{kIcon - kArm, kIcon}, {kIcon, kIcon}, {kIcon, kIcon - kArm}},
};
const lv_point_precise_t kCollapse[kCorners][3] = {
    {{0, kArm}, {kArm, kArm}, {kArm, 0}},
    {{kIcon - kArm, 0}, {kIcon - kArm, kArm}, {kIcon, kArm}},
    {{0, kIcon - kArm}, {kArm, kIcon - kArm}, {kArm, kIcon}},
    {{kIcon, kIcon - kArm}, {kIcon - kArm, kIcon - kArm}, {kIcon - kArm, kIcon}},
};

void drawIcon(lv_obj_t *arrow, bool full, lv_color_t colour) {
    const lv_point_precise_t(*shape)[3] = full ? kCollapse : kExpand;
    // Centred in the button's content area (inside its border), which is
    // square on the range row and shorter in the top bar.
    lv_obj_update_layout(arrow);
    const int32_t x = (lv_obj_get_content_width(arrow) - kIcon) / 2;
    const int32_t y = (lv_obj_get_content_height(arrow) - kIcon) / 2;
    for (uint32_t i = 0; i < kCorners; ++i) {
        lv_obj_t *line = lv_obj_get_child(arrow, static_cast<int32_t>(i));
        lv_obj_set_pos(line, x, y);
        lv_line_set_points(line, shape[i], 3);
        lv_obj_set_style_line_color(line, colour, LV_PART_MAIN | LV_STATE_DEFAULT);
    }
}

void setHidden(lv_obj_t *obj, bool hidden) {
    if (hidden) {
        lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
    }
}

// The panel's range buttons (its checkable children; the chart, the arrow,
// labels and overlays are not checkable) and the top bar's buttons, into
// `out` with whether each is hidden now. False when they do not all fit.
bool collectButtons(lv_obj_t *panel, lv_obj_t *const (&top_bar_buttons)[kTopBarButtons],
                    ChartFullScreen::HiddenButtons &out) {
    out.clear();
    const uint32_t children = lv_obj_get_child_count(panel);
    for (uint32_t i = 0; i < children; ++i) {
        lv_obj_t *child = lv_obj_get_child(panel, static_cast<int32_t>(i));
        if (!lv_obj_has_flag(child, LV_OBJ_FLAG_CHECKABLE)) continue;
        if (!out.add(child, lv_obj_has_flag(child, LV_OBJ_FLAG_HIDDEN))) return false;
    }
    for (lv_obj_t *button : top_bar_buttons) {
        if (!button) continue;
        if (!out.add(button, lv_obj_has_flag(button, LV_OBJ_FLAG_HIDDEN))) return false;
    }
    return true;
}

}  // namespace

lv_obj_t *createArrow(lv_obj_t *panel, lv_obj_t *chart, lv_color_t colour) {
    lv_obj_t *arrow = lv_obj_create(panel);
    lv_obj_set_size(arrow, kArrowSize, kArrowSize);
    lv_obj_set_style_pad_all(arrow, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_remove_flag(arrow, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICK_FOCUSABLE |
                                                         LV_OBJ_FLAG_GESTURE_BUBBLE | LV_OBJ_FLAG_SCROLL_CHAIN_HOR |
                                                         LV_OBJ_FLAG_SCROLL_CHAIN_VER));
    lv_obj_add_flag(arrow, LV_OBJ_FLAG_CLICKABLE);
    // As the range buttons (screens.c, btn_*_range_1h).
    add_style_style_card_base(arrow);
    lv_obj_set_style_border_width(arrow, 2, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_radius(arrow, 15, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(arrow, 255, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_ext_click_area(arrow, 12);
    for (uint32_t i = 0; i < kCorners; ++i) {
        lv_obj_t *line = lv_line_create(arrow);
        lv_obj_remove_flag(line, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
        lv_obj_set_style_line_width(line, 3, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_line_rounded(line, true, LV_PART_MAIN | LV_STATE_DEFAULT);
    }
    placeArrow(arrow, panel, chart, nullptr, false, colour);
    return arrow;
}

void placeArrow(lv_obj_t *arrow, lv_obj_t *panel, lv_obj_t *chart, lv_obj_t *back_button, bool full,
                lv_color_t colour) {
    if (full && back_button) {
        lv_obj_t *top_bar = lv_obj_get_parent(back_button);
        if (lv_obj_get_parent(arrow) != top_bar) lv_obj_set_parent(arrow, top_bar);
        lv_obj_update_layout(back_button);
        lv_obj_set_size(arrow, kTopBarArrowWidth, lv_obj_get_height(back_button));
        lv_obj_set_pos(arrow, lv_obj_get_x(back_button) + lv_obj_get_width(back_button) - kTopBarArrowWidth,
                       lv_obj_get_y(back_button));
    } else {
        if (lv_obj_get_parent(arrow) != panel) lv_obj_set_parent(arrow, panel);
        lv_obj_update_layout(chart);
        lv_obj_set_size(arrow, kArrowSize, kArrowSize);
        // The chart's right edge never moves (the value axis takes its margin on
        // the left), so the arrow lines up with it.
        lv_obj_set_pos(arrow, lv_obj_get_x(chart) + lv_obj_get_width(chart) - kArrowSize, kArrowTop);
    }
    drawIcon(arrow, full, colour);
    lv_obj_remove_flag(arrow, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(arrow);
}

lv_obj_t *createHost(lv_obj_t *page, lv_obj_t *top_bar) {
    lv_obj_update_layout(page);
    const int32_t top = lv_obj_get_y(top_bar) + lv_obj_get_height(top_bar);
    lv_obj_t *host = lv_obj_create(page);
    lv_obj_remove_style_all(host);
    add_style_style_screen_bg(host);
    lv_obj_set_style_bg_opa(host, 255, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_remove_flag(host, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
    lv_obj_set_pos(host, 0, top);
    lv_obj_set_size(host, lv_obj_get_width(page), lv_obj_get_height(page) - top);
    lv_obj_add_flag(host, LV_OBJ_FLAG_HIDDEN);
    return host;
}

Enter enter(lv_obj_t *host, lv_obj_t *panel, lv_obj_t *chart, lv_obj_t *const (&top_bar_buttons)[kTopBarButtons],
            Saved &saved) {
    lv_obj_update_layout(panel);
    ChartFullScreen::Layout normal;
    normal.panel.y = lv_obj_get_y(panel);
    normal.panel.height = lv_obj_get_height(panel);
    normal.chart.y = lv_obj_get_y(chart);
    normal.chart.height = lv_obj_get_height(chart);
    ChartFullScreen::Layout full;
    if (!ChartFullScreen::fullLayout(normal, lv_obj_get_height(host), full)) return Enter::LayoutDoesNotFit;
    ChartFullScreen::HiddenButtons buttons;
    if (!collectButtons(panel, top_bar_buttons, buttons)) return Enter::TooManyButtons;
    saved.panel = panel;
    saved.chart = chart;
    saved.parent = lv_obj_get_parent(panel);
    saved.index = lv_obj_get_index(panel);
    saved.normal = normal;
    saved.buttons = buttons;
    lv_obj_set_parent(panel, host);
    lv_obj_set_y(panel, full.panel.y);
    lv_obj_set_height(panel, full.panel.height);
    lv_obj_set_y(chart, full.chart.y);
    lv_obj_set_height(chart, full.chart.height);
    hideButtons(saved);
    lv_obj_remove_flag(host, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(host);
    return Enter::Entered;
}

void hideButtons(const Saved &saved) {
    for (size_t i = 0; i < saved.buttons.count(); ++i) {
        lv_obj_t *button = static_cast<lv_obj_t *>(saved.buttons.button(i));
        if (lv_obj_is_valid(button)) lv_obj_add_flag(button, LV_OBJ_FLAG_HIDDEN);
    }
}

void leave(lv_obj_t *host, Saved &saved) {
    for (size_t i = 0; i < saved.buttons.count(); ++i) {
        lv_obj_t *button = static_cast<lv_obj_t *>(saved.buttons.button(i));
        if (lv_obj_is_valid(button)) setHidden(button, saved.buttons.wasHidden(i));
    }
    // The page may have been deleted with its objects (screen unloaded).
    if (saved.panel && lv_obj_is_valid(saved.panel) && lv_obj_is_valid(saved.parent)) {
        lv_obj_set_parent(saved.panel, saved.parent);
        lv_obj_move_to_index(saved.panel, saved.index);
        lv_obj_set_y(saved.panel, saved.normal.panel.y);
        lv_obj_set_height(saved.panel, saved.normal.panel.height);
        lv_obj_set_y(saved.chart, saved.normal.chart.y);
        lv_obj_set_height(saved.chart, saved.normal.chart.height);
    }
    if (host && lv_obj_is_valid(host)) lv_obj_add_flag(host, LV_OBJ_FLAG_HIDDEN);
    saved = Saved{};
}

}  // namespace ChartFullScreenView
