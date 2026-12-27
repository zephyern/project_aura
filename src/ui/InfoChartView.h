// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// Every sensor page shows either its text or its chart. The last pick made
// with the chart/text button applies to every sensor page and is saved in the
// config file ("ui" section, key "info_chart_view"), so it survives a restart.
// A page with no chart (AH, MR, DP and AQI unless charts.derived_enabled is
// on, or pressure before the altitude is set) shows its text and leaves the
// saved pick alone.
namespace InfoChartView {

// Whether a page shows its chart.
bool shows(bool saved_chart, bool page_has_chart);

// The saved pick after the chart/text button is tapped on a page. On a page
// with no chart the button is hidden, so the pick stays as it was.
bool afterToggle(bool saved_chart, bool page_has_chart);

}  // namespace InfoChartView
