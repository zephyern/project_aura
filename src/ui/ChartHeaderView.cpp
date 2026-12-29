// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/ChartHeaderView.h"

namespace ChartHeaderView {
namespace {

bool shown(lv_obj_t *obj) { return obj && !lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN); }

const char *formText(const ChartHeaderTitle::Text &text, ChartHeaderTitle::Form form) {
    return form == ChartHeaderTitle::Form::SmallTwoLines ? text.two_lines : text.one_line;
}

const lv_font_t *formFont(const Fonts &fonts, ChartHeaderTitle::Form form) {
    return form == ChartHeaderTitle::Form::Large ? fonts.large : fonts.small;
}

// The label at its natural width (lines break only at '\n').
void setNatural(lv_obj_t *label, const lv_font_t *font, const char *text) {
    lv_obj_set_style_text_font(label, font, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_size(label, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_label_set_text(label, text);
}

int32_t naturalWidth(lv_obj_t *label, const lv_font_t *font, const char *text) {
    setNatural(label, font, text);
    lv_obj_update_layout(label);
    return lv_obj_get_width(label);
}

} // namespace

bool room(lv_obj_t *top_bar, std::initializer_list<lv_obj_t *> before, std::initializer_list<lv_obj_t *> after,
          Span &out) {
    if (!top_bar) return false;
    lv_obj_update_layout(top_bar);
    int32_t left = 0;
    for (lv_obj_t *obj : before) {
        if (shown(obj) && lv_obj_get_x(obj) + lv_obj_get_width(obj) > left) {
            left = lv_obj_get_x(obj) + lv_obj_get_width(obj);
        }
    }
    int32_t right = lv_obj_get_content_width(top_bar);
    for (lv_obj_t *obj : after) {
        if (shown(obj) && lv_obj_get_x(obj) < right) right = lv_obj_get_x(obj);
    }
    out.left = left + kGap;
    out.right = right - kGap;
    return out.width() > 0;
}

Span placeArrows(lv_obj_t *prev, lv_obj_t *next, const Span &span) {
    lv_obj_set_x(prev, span.left);
    lv_obj_set_x(next, span.right - lv_obj_get_width(next));
    Span inner;
    inner.left = span.left + lv_obj_get_width(prev);
    inner.right = span.right - lv_obj_get_width(next);
    return inner;
}

bool place(lv_obj_t *label, const Span &span, const Fonts &fonts, const ChartHeaderTitle::Text &text,
           ChartHeaderTitle::Form &form) {
    int32_t widths[ChartHeaderTitle::kFormCount] = {};
    for (size_t i = 0; i < ChartHeaderTitle::kFormCount; ++i) {
        const auto f = static_cast<ChartHeaderTitle::Form>(i);
        widths[i] = naturalWidth(label, formFont(fonts, f), formText(text, f));
    }
    const bool fits = ChartHeaderTitle::choose(widths, span.width(), form);
    if (!fits) form = ChartHeaderTitle::Form::SmallTwoLines;
    setNatural(label, formFont(fonts, form), formText(text, form));
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_width(label, span.width() > 0 ? span.width() : 1);
    if (!fits) {
        // Cut off at the top bar's height rather than spill out of it.
        lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_height(label, lv_obj_get_content_height(lv_obj_get_parent(label)));
    }
    lv_obj_align(label, LV_ALIGN_LEFT_MID, span.left, 0);
    return fits;
}

} // namespace ChartHeaderView
