// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "web/WebContext.h"

// GET /api/charts/long: the web dashboard's long chart ranges, read from the
// long-term history on the SD card (WebLongChartsApiUtils).
namespace WebLongChartsHandlers {

void handleData(WebHandlerContext &context, bool ota_busy, const char *ota_busy_json);

} // namespace WebLongChartsHandlers
