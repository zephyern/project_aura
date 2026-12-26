// SPDX-FileCopyrightText: 2025-2026 Volodymyr Papush (21CNCStudio)
// SPDX-License-Identifier: GPL-3.0-or-later
// GPL-3.0-or-later: https://www.gnu.org/licenses/gpl-3.0.html
// Want to use this code in a commercial product while keeping modifications proprietary?
// Purchase a Commercial License: see COMMERCIAL_LICENSE_SUMMARY.md

#include "web/WebDailyHistoryHandlers.h"

#include <ArduinoJson.h>
#include <errno.h>
#include <stdio.h>

#include "core/Logger.h"
#include "modules/DailyExtremaHistory.h"
#include "modules/FeatureSettings.h"
#include "modules/LongHistory.h"
#include "modules/SdCardManager.h"
#include "modules/StorageHealth.h"
#include "modules/StorageManager.h"
#include "ui/StorageStatusMessage.h"
#include "web/WebChartsSettingsApiUtils.h"
#include "web/WebResponseUtils.h"

namespace {

constexpr size_t kCsvStreamBufferSize = 768;

class ScopedSdFileLock {
public:
    explicit ScopedSdFileLock(SdCardManager &sd_card, uint32_t timeout_ms = 5000)
        : sd_card_(sd_card), locked_(sd_card.acquireFileAccess(timeout_ms)) {}

    ~ScopedSdFileLock() {
        if (locked_) {
            sd_card_.releaseFileAccess();
        }
    }

    ScopedSdFileLock(const ScopedSdFileLock &) = delete;
    ScopedSdFileLock &operator=(const ScopedSdFileLock &) = delete;

    bool locked() const { return locked_; }

private:
    SdCardManager &sd_card_;
    bool locked_ = false;
};

void fill_file_status(ArduinoJson::JsonObject target, SdCardManager &sd_card, const char *path) {
    target["path"] = path ? path : "";
    bool exists = false;
    size_t size = 0;
    const bool checked = path && sd_card.fileInfo(path, exists, size);
    target["exists"] = exists;
    target["size_bytes"] = exists ? size : 0;
    if (!checked) {
        target["error"] = "stat failed";
    }
}

const char *failure_kind_text(DailyStorageFailureKind kind) {
    switch (kind) {
        case DailyStorageFailureKind::None: return "none";
        case DailyStorageFailureKind::Busy: return "busy";
        case DailyStorageFailureKind::Missing: return "missing";
        case DailyStorageFailureKind::Io: return "io";
        case DailyStorageFailureKind::NoSpace: return "no_space";
        case DailyStorageFailureKind::ReadOnly: return "read_only";
        case DailyStorageFailureKind::Invalid: return "invalid";
        case DailyStorageFailureKind::Unknown: return "unknown";
    }
    return "unknown";
}

void fill_state_file_status(ArduinoJson::JsonObject target, SdCardManager &sd_card) {
    target["path"] = "/aura/history/current_day.*.bin";
    const char *paths[] = {
        DailyExtremaHistory::kStatePathA,
        DailyExtremaHistory::kStatePathB,
        DailyExtremaHistory::kLegacyStatePath,
    };
    bool any_exists = false;
    size_t total_size = 0;
    for (const char *path : paths) {
        bool exists = false;
        size_t size = 0;
        if (!sd_card.fileInfo(path, exists, size)) {
            target["exists"] = any_exists;
            target["size_bytes"] = total_size;
            target["error"] = "stat failed";
            return;
        }
        if (exists) {
            any_exists = true;
            total_size += size;
        }
    }
    target["exists"] = any_exists;
    target["size_bytes"] = total_size;
}

void send_json(WebRequest &server, int status_code, ArduinoJson::JsonDocument &doc) {
    String json;
    serializeJson(doc, json);
    WebResponseUtils::sendNoStoreHeaders(server);
    server.send(status_code, "application/json", json);
}

void send_error(WebRequest &server, int status_code, const char *message) {
    ArduinoJson::JsonDocument doc;
    ArduinoJson::JsonObject root = doc.to<ArduinoJson::JsonObject>();
    root["success"] = false;
    root["error"] = message ? message : "Unknown error";
    send_json(server, status_code, doc);
}

bool require_sd_ready(WebHandlerContext &context,
                      bool ota_busy,
                      const char *ota_busy_json,
                      WebRequest *&server) {
    server = context.server;
    if (!server) {
        return false;
    }
    if (ota_busy) {
        WebResponseUtils::sendNoStoreHeaders(*server);
        server->send(503, "application/json", ota_busy_json);
        return false;
    }
    if (!WebDailyHistoryHandlers::sdCardReady(context)) {
        send_error(*server, 503, "SD card is not mounted");
        return false;
    }
    return true;
}

bool remove_if_exists(SdCardManager &sd_card, const char *path, bool &existed) {
    existed = false;
    bool exists = false;
    size_t size = 0;
    if (!sd_card.fileInfo(path, exists, size)) {
        return false;
    }
    existed = exists;
    return sd_card.removeFile(path);
}

void add_remove_result(ArduinoJson::JsonArray results,
                       const char *path,
                       bool existed,
                       bool ok) {
    ArduinoJson::JsonObject item = results.add<ArduinoJson::JsonObject>();
    item["path"] = path ? path : "";
    item["existed"] = existed;
    item["removed"] = existed && ok;
    item["ok"] = ok;
}

// --- Long-term history (history.log_enabled on; docs/LONG_HISTORY.md) ---
// It only adds to the upstream daily history: the status, the daily CSV and
// today's CSV are the upstream ones whether the log is on or not.

bool long_history_on(const WebHandlerContext &context) {
    return context.long_history && context.long_history->enabled();
}

// Added to the status while the log runs: the earliest day it holds (the
// clear buttons say what they delete with it).
void fill_long_status(ArduinoJson::JsonObject root, WebHandlerContext &context) {
    ArduinoJson::JsonObject long_history = root["long_history"].to<ArduinoJson::JsonObject>();
    char first_day[16] = {};
    if (context.long_history->firstDay(first_day, sizeof(first_day))) long_history["first_day"] = first_day;
    // The device alert bar's storage line, in English (docs/LONG_HISTORY.md,
    // "Web page"): the page shows it in red for errors.
    const StorageHealth::Status health = context.long_history->health();
    const StorageStatusMessage::Message message = StorageStatusMessage::buildEnglish(health, time(nullptr));
    ArduinoJson::JsonObject storage = long_history["storage"].to<ArduinoJson::JsonObject>();
    storage["state"] = StorageHealth::kindName(health.kind);
    storage["text"] = message.shown ? message.text : "OK";
    storage["level"] = StorageHealth::isError(health.kind) ? "error"
                     : (health.kind == StorageHealth::Kind::Full || health.kind == StorageHealth::Kind::LowSpace)
                         ? "warn"
                         : "ok";
}

// The clears run the long-term part first: it can refuse (busy, clock not
// set) with nothing deleted, and then the upstream part is not run either.
bool send_op_refusal(WebRequest &server, LongHistory::OpStatus status) {
    switch (status) {
        case LongHistory::OpStatus::Busy:
            send_error(server, 503, "Long-term history is busy; try again");
            return true;
        case LongHistory::OpStatus::Off:
            send_error(server, 503, "Long-term history is not running; see the device log");
            return true;
        case LongHistory::OpStatus::NoTime:
            send_error(server, 409, "Device time is not set; today is unknown");
            return true;
        case LongHistory::OpStatus::Done:
            return false;
    }
    send_error(server, 500, "Long-term history operation failed");
    return true;
}

void add_op_results(ArduinoJson::JsonArray files, const LongHistory::OpResults &results) {
    for (const LongHistory::OpResult &r : results.items) {
        ArduinoJson::JsonObject item = files.add<ArduinoJson::JsonObject>();
        item["path"] = r.path.c_str();
        item["existed"] = r.existed;
        item["removed"] = r.removed;
        item["ok"] = r.ok;
    }
}

void send_op_results(WebRequest &server, LongHistory::OpStatus status, const LongHistory::OpResults &results) {
    if (send_op_refusal(server, status)) return;
    ArduinoJson::JsonDocument doc;
    ArduinoJson::JsonObject root = doc.to<ArduinoJson::JsonObject>();
    const bool ok = results.ok();
    root["success"] = ok;
    add_op_results(root["files"].to<ArduinoJson::JsonArray>(), results);
    send_json(server, ok ? 200 : 500, doc);
}

} // namespace

namespace WebDailyHistoryHandlers {

void handleStatus(WebHandlerContext &context, bool ota_busy, const char *ota_busy_json) {
    if (!context.server) {
        return;
    }
    if (ota_busy) {
        WebResponseUtils::sendNoStoreHeaders(*context.server);
        context.server->send(503, "application/json", ota_busy_json);
        return;
    }

    ArduinoJson::JsonDocument doc;
    ArduinoJson::JsonObject root = doc.to<ArduinoJson::JsonObject>();
    root["success"] = true;

    ArduinoJson::JsonObject sd = root["sd"].to<ArduinoJson::JsonObject>();
    if (context.sd_card) {
        const SdCardManager::Status status = context.sd_card->status();
        sd["state"] = SdCardPolicy::stateText(status.state);
        sd["optional"] = true;
        sd["optional_card_absent"] = status.optional_card_absent;
        sd["mounted"] = status.mounted;
        sd["attempted"] = status.attempted;
        sd["ready"] = status.ready;
        sd["can_reconnect"] = status.can_reconnect;
        sd["recovery_pending"] = status.recovery_pending;
        sd["recovering"] = status.recovering;
        sd["recovery_paused"] = status.recovery_paused;
        sd["recovery_blocked"] = status.recovery_blocked;
        sd["recovery_retry_ms"] = status.recovery_retry_ms;
        sd["recovery_attempts"] = status.recovery_attempts;
        sd["recovery_successes"] = status.recovery_successes;
        sd["write_verification_pending"] = status.write_verification_pending;
        sd["has_successful_write"] = status.has_successful_write;
        sd["last_write_age_ms"] = status.last_write_age_ms;
        ArduinoJson::JsonObject first = sd["first_error"].to<ArduinoJson::JsonObject>();
        first["operation"] = status.first_error_operation;
        first["stage"] = status.first_error_stage;
        first["code"] = status.first_error_code;
        first["domain"] = status.first_error_domain;
        first["uptime_ms"] = status.first_error_ms;
        sd["mount_point"] = status.mount_point;
        sd["card_size_bytes"] = status.card_size_bytes;
        sd["filesystem_total_bytes"] = status.filesystem_total_bytes;
        sd["filesystem_free_bytes"] = status.filesystem_free_bytes;
        sd["last_error"] = status.last_error;
        sd["last_error_code"] = status.last_error_code;
        sd["runtime_healthy"] = status.runtime_healthy;
        sd["write_fault"] = status.write_fault;
        sd["runtime_error_kind"] = failure_kind_text(status.runtime_failure_kind);
        sd["runtime_error_code"] = status.runtime_error_code;
        sd["last_operation"] = status.last_operation;
        sd["last_stage"] = status.last_stage;
        sd["runtime_error"] = status.runtime_error;
        sd["last_failure_ms"] = status.last_failure_ms;
        sd["last_write_success_ms"] = status.last_write_success_ms;
        sd["consecutive_failures"] = status.consecutive_failures;
        sd["total_failures"] = status.total_failures;
        sd["busy_count"] = status.busy_count;
    } else {
        sd["state"] = "manager_unavailable";
        sd["optional"] = true;
        sd["mounted"] = false;
        sd["attempted"] = false;
        sd["last_error"] = "SD manager unavailable";
        sd["last_error_code"] = 0;
    }

    ArduinoJson::JsonObject daily = root["daily"].to<ArduinoJson::JsonObject>();
    daily["csv_path"] = DailyExtremaHistory::kDailyCsvPath;
    if (context.daily_extrema) {
        daily["current_day"] = context.daily_extrema->currentDayKey();
        daily["current_sample_count"] = context.daily_extrema->currentSampleCount();
        daily["last_write_ok"] = context.daily_extrema->lastWriteOk();
        daily["current_day_units_c"] = context.daily_extrema->currentDayUnitsC();
        daily["preferred_units_c"] = context.daily_extrema->preferredUnitsC();
        daily["pending_day_count"] = context.daily_extrema->pendingDayCount();
        daily["oldest_pending_day"] = context.daily_extrema->oldestPendingDayKey();
        daily["dropped_pending_days"] = context.daily_extrema->droppedPendingDayCount();
        daily["pending_retry_ms"] = context.daily_extrema->pendingRetryRemainingMs(millis());
    } else {
        daily["current_day"] = 0;
        daily["current_sample_count"] = 0;
        daily["last_write_ok"] = false;
        daily["current_day_units_c"] = true;
        daily["preferred_units_c"] = true;
        daily["pending_day_count"] = 0;
        daily["oldest_pending_day"] = 0;
        daily["dropped_pending_days"] = 0;
        daily["pending_retry_ms"] = 0;
    }

    ArduinoJson::JsonObject files = root["files"].to<ArduinoJson::JsonObject>();
    if (context.sd_card && context.sd_card->isReady()) {
        fill_state_file_status(files["current_day_state"].to<ArduinoJson::JsonObject>(),
                               *context.sd_card);
        fill_file_status(files["daily_csv"].to<ArduinoJson::JsonObject>(),
                         *context.sd_card,
                         DailyExtremaHistory::kDailyCsvPath);
    }
    if (long_history_on(context)) fill_long_status(root, context);

    send_json(*context.server, 200, doc);
}

void handleReconnect(WebHandlerContext &context, bool ota_busy, const char *ota_busy_json) {
    if (!context.server) return;
    if (ota_busy) {
        WebResponseUtils::sendNoStoreHeaders(*context.server);
        context.server->send(503, "application/json", ota_busy_json);
        return;
    }
    if (!context.sd_card || !context.sd_card->requestRecovery()) {
        send_error(*context.server, 409, "SD reconnect unavailable; check SD status");
        return;
    }
    ArduinoJson::JsonDocument doc;
    doc["success"] = true;
    doc["queued"] = true;
    send_json(*context.server, 202, doc);
}

void handleCsv(WebHandlerContext &context, bool ota_busy, const char *ota_busy_json) {
    if (!context.server) {
        return;
    }
    WebRequest &server = *context.server;
    if (ota_busy) {
        WebResponseUtils::sendNoStoreHeaders(server);
        server.send(503, "application/json", ota_busy_json);
        return;
    }
    if (!context.sd_card || !context.sd_card->isReady()) {
        send_error(server, 503, "SD card is not mounted");
        return;
    }
    ScopedSdFileLock file_lock(*context.sd_card);
    if (!file_lock.locked()) {
        send_error(server, 503, "SD card is busy");
        return;
    }

    bool exists = false;
    size_t file_size = 0;
    if (!context.sd_card->fileInfoLocked(DailyExtremaHistory::kDailyCsvPath, exists, file_size)) {
        send_error(server, 500, "Failed to inspect daily history CSV");
        return;
    }
    if (!exists) {
        send_error(server, 404, "Daily history CSV is not available yet");
        return;
    }

    FILE *file = context.sd_card->openReadLocked(DailyExtremaHistory::kDailyCsvPath);
    if (!file) {
        send_error(server, 500, "Failed to open daily history CSV");
        return;
    }

    WebResponseUtils::sendNoStoreHeaders(server);
    server.sendHeader("Content-Disposition", "attachment; filename=\"aura-daily-history.csv\"");
    if (!server.beginStreamResponse(200, "text/csv; charset=utf-8", file_size)) {
        fclose(file);
        return;
    }

    uint8_t buffer[kCsvStreamBufferSize];
    size_t sent = 0;
    int last_error = 0;
    bool ok = true;
    bool sd_read_failed = false;
    while (sent < file_size) {
        const size_t remaining = file_size - sent;
        const size_t to_read = remaining < sizeof(buffer) ? remaining : sizeof(buffer);
        errno = 0;
        const size_t read = fread(buffer, 1, to_read, file);
        if (read == 0) {
            if (ferror(file)) {
                context.sd_card->noteStreamReadFailure("read", errno);
                sd_read_failed = true;
            }
            ok = false;
            break;
        }
        size_t chunk_sent = 0;
        while (chunk_sent < read) {
            if (!server.waitUntilWritable(250, last_error)) {
                ok = false;
                break;
            }
            const int32_t written =
                server.writeStreamChunk(buffer + chunk_sent, read - chunk_sent, last_error);
            if (written <= 0) {
                ok = false;
                break;
            }
            chunk_sent += static_cast<size_t>(written);
            sent += static_cast<size_t>(written);
        }
        if (!ok || !server.clientConnected()) {
            ok = false;
            break;
        }
    }
    errno = 0;
    if (fclose(file) != 0) {
        context.sd_card->noteStreamReadFailure("close", errno);
        sd_read_failed = true;
        ok = false;
    } else if (!sd_read_failed) {
        context.sd_card->noteStreamReadSuccess();
    }

    if (ok) {
        server.endStreamResponse();
    } else {
        Logger::log(Logger::Warn,
                    "Web",
                    "daily history CSV stream interrupted sent=%u/%u err=%d",
                    static_cast<unsigned>(sent),
                    static_cast<unsigned>(file_size),
                    last_error);
    }
}

void handleCurrentDayCsv(WebHandlerContext &context, bool ota_busy, const char *ota_busy_json) {
    if (!context.server) {
        return;
    }
    WebRequest &server = *context.server;
    if (ota_busy) {
        WebResponseUtils::sendNoStoreHeaders(server);
        server.send(503, "application/json", ota_busy_json);
        return;
    }
    if (!context.daily_extrema) {
        send_error(server, 503, "Daily history is not available");
        return;
    }

    String csv;
    if (!context.daily_extrema->currentDayCsv(csv, true)) {
        send_error(server, 404, "Current day history is not available yet");
        return;
    }

    WebResponseUtils::sendNoStoreHeaders(server);
    server.sendHeader("Content-Disposition", "attachment; filename=\"aura-current-day-history.csv\"");
    server.send(200, "text/csv; charset=utf-8", csv);
}

void handleClearHistory(WebHandlerContext &context, bool ota_busy, const char *ota_busy_json) {
    WebRequest *server = nullptr;
    if (!require_sd_ready(context, ota_busy, ota_busy_json, server)) {
        return;
    }
    LongHistory::OpResults long_results;
    const bool with_long = long_history_on(context);
    if (with_long && send_op_refusal(*server, context.long_history->clearAll(long_results))) return;

    DailyExtremaHistory::ClearCurrentDayResult clear_result{};
    if (context.daily_extrema) {
        clear_result = context.daily_extrema->clearCurrentDay(true, true);
    }

    bool daily_existed = false;
    const bool daily_ok =
        remove_if_exists(*context.sd_card, DailyExtremaHistory::kDailyCsvPath, daily_existed);
    const bool state_ok = clear_result.ok;
    const bool state_existed = clear_result.state_existed;

    ArduinoJson::JsonDocument doc;
    ArduinoJson::JsonObject root = doc.to<ArduinoJson::JsonObject>();
    const bool ok = daily_ok && state_ok && (!with_long || long_results.ok());
    root["success"] = ok;
    ArduinoJson::JsonArray files = root["files"].to<ArduinoJson::JsonArray>();
    add_remove_result(files, DailyExtremaHistory::kDailyCsvPath, daily_existed, daily_ok);
    add_remove_result(files, "/aura/history/current_day.*.bin", state_existed, state_ok);
    if (with_long) add_op_results(files, long_results);
    send_json(*server, ok ? 200 : 500, doc);
}

void handleClearCurrentDay(WebHandlerContext &context, bool ota_busy, const char *ota_busy_json) {
    WebRequest *server = nullptr;
    if (!require_sd_ready(context, ota_busy, ota_busy_json, server)) {
        return;
    }
    LongHistory::OpResults long_results;
    const bool with_long = long_history_on(context);
    if (with_long && send_op_refusal(*server, context.long_history->clearToday(time(nullptr), long_results))) {
        return;
    }

    DailyExtremaHistory::ClearCurrentDayResult clear_result{};
    if (context.daily_extrema) {
        clear_result = context.daily_extrema->clearCurrentDay(true);
    }
    const bool state_ok = clear_result.ok;
    const bool state_existed = clear_result.state_existed;

    ArduinoJson::JsonDocument doc;
    ArduinoJson::JsonObject root = doc.to<ArduinoJson::JsonObject>();
    const bool ok = state_ok && (!with_long || long_results.ok());
    root["success"] = ok;
    ArduinoJson::JsonArray files = root["files"].to<ArduinoJson::JsonArray>();
    add_remove_result(files, "/aura/history/current_day.*.bin", state_existed, state_ok);
    if (with_long) add_op_results(files, long_results);
    send_json(*server, ok ? 200 : 500, doc);
}

void handleClearFuture(WebHandlerContext &context, bool ota_busy, const char *ota_busy_json) {
    WebRequest *server = nullptr;
    if (!require_sd_ready(context, ota_busy, ota_busy_json, server)) {
        return;
    }
    if (!long_history_on(context)) {
        send_error(*server, 409, "The long-term history log is off");
        return;
    }
    LongHistory::OpResults results;
    send_op_results(*server, context.long_history->clearFuture(time(nullptr), results), results);
}

void fillHistorySettings(ArduinoJson::JsonObject root, const WebHandlerContext &context) {
    const Config::StoredConfig &cfg = context.storage->config();
    root["log_enabled"] = cfg.history_log_enabled;
    root["full_action"] = StorageHealth::fullActionName(cfg.history_full_action);
    // The log starts and stops at once; it differs from the saved switch only
    // when the log could not start at all (logged at start).
    root["log_running"] = long_history_on(context);
    root["log_failed"] = cfg.history_log_enabled && !long_history_on(context);
}

bool sdCardReady(const WebHandlerContext &context) { return context.sd_card && context.sd_card->isReady(); }

bool sendFeatureSaveError(WebRequest &server, FeatureSettings::Result result, const char *save_failed_message) {
    switch (result) {
        case FeatureSettings::Result::Saved:
            return false;
        case FeatureSettings::Result::CardRequired: {
            ArduinoJson::JsonDocument doc;
            ArduinoJson::JsonObject root = doc.to<ArduinoJson::JsonObject>();
            root["success"] = false;
            root["error"] = FeatureSettings::kCardRequiredMessage;
            root["error_code"] = "card_required";
            send_json(server, 409, doc);
            return true;
        }
        case FeatureSettings::Result::SaveFailed:
            send_error(server, 500, save_failed_message);
            return true;
        case FeatureSettings::Result::LogBusy:
            send_error(server, 503, FeatureSettings::kLogBusyMessage);
            return true;
        case FeatureSettings::Result::LogUnavailable:
            send_error(server, 500, FeatureSettings::kLogUnavailableMessage);
            return true;
    }
    send_error(server, 500, save_failed_message);
    return true;
}

void handleSettingsGet(WebHandlerContext &context) {
    if (!context.server) return;
    if (!context.storage) {
        send_error(*context.server, 503, "Storage unavailable");
        return;
    }
    ArduinoJson::JsonDocument doc;
    ArduinoJson::JsonObject root = doc.to<ArduinoJson::JsonObject>();
    root["success"] = true;
    fillHistorySettings(root, context);
    send_json(*context.server, 200, doc);
}

void handleSettingsPost(WebHandlerContext &context, bool ota_busy, const char *ota_busy_json) {
    WebRequest *server = context.server;
    if (!server) return;
    if (ota_busy) {
        WebResponseUtils::sendNoStoreHeaders(*server);
        server->send(503, "application/json", ota_busy_json);
        return;
    }
    if (!context.storage || !context.long_history) {
        send_error(*server, 503, !context.storage ? "Storage unavailable" : "Daily history unavailable");
        return;
    }
    ArduinoJson::JsonDocument body;
    if (deserializeJson(body, server->arg("plain")) != ArduinoJson::DeserializationError::Ok ||
        !body.is<ArduinoJson::JsonObjectConst>()) {
        send_error(*server, 400, "Body must be a JSON object");
        return;
    }
    // Both fields are required and nothing else is accepted.
    ArduinoJson::JsonObjectConst obj = body.as<ArduinoJson::JsonObjectConst>();
    for (ArduinoJson::JsonPairConst kv : obj) {
        const char *key = kv.key().c_str();
        if (strcmp(key, "log_enabled") != 0 && strcmp(key, "full_action") != 0) {
            String message = String("Unknown field: ") + key + " (fields: log_enabled, full_action)";
            send_error(*server, 400, message.c_str());
            return;
        }
    }
    if (!obj["log_enabled"].is<bool>()) {
        send_error(*server, 400, "log_enabled must be true or false");
        return;
    }
    StorageHealth::FullAction action = StorageHealth::kDefaultFullAction;
    if (!obj["full_action"].is<const char *>() ||
        !StorageHealth::parseFullAction(obj["full_action"].as<const char *>(), action)) {
        send_error(*server, 400, "full_action must be auto_delete or stop_recording");
        return;
    }
    const FeatureSettings::Result result = FeatureSettings::saveHistory(
        *context.storage, *context.long_history, sdCardReady(context), obj["log_enabled"].as<bool>(), action);
    if (sendFeatureSaveError(*server, result, "Failed to save history settings")) return;
    ArduinoJson::JsonDocument doc;
    ArduinoJson::JsonObject root = doc.to<ArduinoJson::JsonObject>();
    root["success"] = true;
    fillHistorySettings(root, context);
    WebChartsSettingsApiUtils::fillSettingsJson(root["charts"].to<ArduinoJson::JsonObject>(),
                                                context.storage->config().charts);
    send_json(*server, 200, doc);
}

} // namespace WebDailyHistoryHandlers
