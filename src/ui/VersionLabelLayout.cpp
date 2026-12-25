// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/VersionLabelLayout.h"

#include "ui/screens.h"

namespace VersionLabelLayout {

void apply() {
    if (objects.label_boot_ver) {
        lv_obj_set_width(objects.label_boot_ver, kBootLabelWidth);
        lv_obj_set_x(objects.label_boot_ver, (800 - kBootLabelWidth) / 2);
    }
    if (objects.lbl_diag_app_ver) {
        lv_obj_update_layout(objects.lbl_diag_app_ver);
        lv_obj_set_width(objects.lbl_diag_app_ver,
                         kDiagLabelRight - lv_obj_get_x(objects.lbl_diag_app_ver));
        lv_label_set_long_mode(objects.lbl_diag_app_ver, LV_LABEL_LONG_MODE_SCROLL_CIRCULAR);
    }
    if (objects.container_about_text) {
        lv_obj_set_pos(objects.container_about_text, kAboutTextX, kAboutTextY);
        lv_obj_set_width(objects.container_about_text, kAboutTextWidth);
        lv_obj_set_style_text_line_space(objects.container_about_text, kAboutLineSpace,
                                         LV_PART_MAIN | LV_STATE_DEFAULT);
    }
    if (objects.about_qr) {
        lv_obj_set_y(objects.about_qr, kAboutQrY);
    }
}

} // namespace VersionLabelLayout
