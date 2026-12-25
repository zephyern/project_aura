// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "modules/WeatherManager.h"
#include "ui/UiOutdoorTemp.h"

// The web charts' outdoor temperature line (docs/WEATHER.md) follows the
// device's own rule for its temperature chart: on exactly when the outdoor
// half of the temperature card is shown (UiOutdoorTemp::resolve), that is
// while weather is on.
namespace WebOutdoorCharts {

inline bool on(const WeatherManager &weather) {
    return UiOutdoorTemp::resolve(weather.snapshot().status).visible;
}

} // namespace WebOutdoorCharts
