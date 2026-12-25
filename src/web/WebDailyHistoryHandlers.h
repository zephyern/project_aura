// SPDX-FileCopyrightText: 2025-2026 Volodymyr Papush (21CNCStudio)
// SPDX-License-Identifier: GPL-3.0-or-later
// GPL-3.0-or-later: https://www.gnu.org/licenses/gpl-3.0.html
// Want to use this code in a commercial product while keeping modifications proprietary?
// Purchase a Commercial License: see COMMERCIAL_LICENSE_SUMMARY.md

#pragma once

#include <ArduinoJson.h>

#include "modules/FeatureSettings.h"
#include "web/WebContext.h"

namespace WebDailyHistoryHandlers {

void handleStatus(WebHandlerContext &context, bool ota_busy, const char *ota_busy_json);
void handleReconnect(WebHandlerContext &context, bool ota_busy, const char *ota_busy_json);
void handleCsv(WebHandlerContext &context, bool ota_busy, const char *ota_busy_json);
void handleCurrentDayCsv(WebHandlerContext &context, bool ota_busy, const char *ota_busy_json);
void handleClearHistory(WebHandlerContext &context, bool ota_busy, const char *ota_busy_json);
void handleClearCurrentDay(WebHandlerContext &context, bool ota_busy, const char *ota_busy_json);
// Long-term history only (409 when the log is off).
void handleClearFuture(WebHandlerContext &context, bool ota_busy, const char *ota_busy_json);
// history.log_enabled (applied at the next boot) and history.full_action (applied at once).
// The POST answers with these fields plus "charts" (the chart switches), since
// turning the log off also turns off the Month, Year and Lifetime ranges.
void handleSettingsGet(WebHandlerContext &context);
void handleSettingsPost(WebHandlerContext &context, bool ota_busy, const char *ota_busy_json);

// Shared with the chart settings handler (modules/FeatureSettings.h).
// The history settings fields of the GET above.
void fillHistorySettings(ArduinoJson::JsonObject root, const WebHandlerContext &context);
// True when the SD card is mounted and usable now.
bool sdCardReady(const WebHandlerContext &context);
// Sends the error for a FeatureSettings result other than Saved: 409 with
// error_code "card_required" and FeatureSettings::kCardRequiredMessage, or 500
// with `save_failed_message`. False (nothing sent) for Saved.
bool sendFeatureSaveError(WebRequest &server, FeatureSettings::Result result, const char *save_failed_message);

} // namespace WebDailyHistoryHandlers
