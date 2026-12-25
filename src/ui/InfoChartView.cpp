// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/InfoChartView.h"

namespace InfoChartView {

bool shows(bool saved_chart, bool page_has_chart) {
    return saved_chart && page_has_chart;
}

bool afterToggle(bool saved_chart, bool page_has_chart) {
    if (!page_has_chart) return saved_chart;
    return !saved_chart;
}

}  // namespace InfoChartView
