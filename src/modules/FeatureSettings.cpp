// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "modules/FeatureSettings.h"

#include "core/Logger.h"
#include "modules/LongHistory.h"
#include "modules/WeatherManager.h"

namespace FeatureSettings {

namespace {

// The ranges drawn from the history log.
constexpr bool ChartsSettings::Values::*kLogRanges[] = {
    &ChartsSettings::Values::month_enabled,
    &ChartsSettings::Values::year_enabled,
    &ChartsSettings::Values::lifetime_enabled,
};

// True when `after` turns on the log or a range that `before` has off.
bool turnsOnCardUse(const Config::StoredConfig &before, bool log_after, const ChartsSettings::Values &after) {
    if (log_after && !before.history_log_enabled) return true;
    for (bool ChartsSettings::Values::*range : kLogRanges) {
        if (after.*range && !(before.charts.*range)) return true;
    }
    return false;
}

// The one save behind saveHistory and saveCharts: saved, then applied.
Result save(StorageManager &storage, LongHistory &history, bool card_ready, bool log_enabled,
            StorageHealth::FullAction full_action, const ChartsSettings::Values &charts) {
    const Config::StoredConfig &cfg = storage.config();
    if (!card_ready && turnsOnCardUse(cfg, log_enabled, charts)) return Result::CardRequired;
    const bool old_log = cfg.history_log_enabled;
    const StorageHealth::FullAction old_action = cfg.history_full_action;
    const ChartsSettings::Values old_charts = cfg.charts;
    if (!storage.saveHistoryAndCharts(log_enabled, full_action, charts)) return Result::SaveFailed;
    // Only a change of the log switches the history; anything else leaves it
    // as it runs.
    if (log_enabled == old_log) {
        history.setFullAction(full_action);
        return Result::Saved;
    }
    history.setFullAction(full_action);
    Result failed = Result::Saved;
    if (log_enabled && !history.attached()) {
        LOGE("FeatureSettings", "history log not turned on: it could not attach at start");
        failed = Result::LogUnavailable;
    } else if (!history.setEnabled(log_enabled)) {
        failed = Result::LogBusy;  // logged by setEnabled
    }
    if (failed == Result::Saved) return Result::Saved;
    // The history did not switch (nothing changed there): undo the save so
    // the stored settings say what runs.
    history.setFullAction(old_action);
    if (!storage.saveHistoryAndCharts(old_log, old_action, old_charts)) {
        LOGE("FeatureSettings", "history log not switched and the previous settings could not be saved back");
    }
    return failed;
}

}  // namespace

bool usesHistoryLog(const ChartsSettings::Values &charts) {
    for (bool ChartsSettings::Values::*range : kLogRanges) {
        if (charts.*range) return true;
    }
    return false;
}

Result saveHistory(StorageManager &storage, LongHistory &history, bool card_ready, bool log_enabled,
                   StorageHealth::FullAction full_action) {
    ChartsSettings::Values charts = storage.config().charts;
    if (!log_enabled) {
        for (bool ChartsSettings::Values::*range : kLogRanges) charts.*range = false;
    }
    return save(storage, history, card_ready, log_enabled, full_action, charts);
}

Result saveCharts(StorageManager &storage, LongHistory &history, bool card_ready,
                  const ChartsSettings::Values &values) {
    const Config::StoredConfig &cfg = storage.config();
    const bool log_enabled = cfg.history_log_enabled || usesHistoryLog(values);
    return save(storage, history, card_ready, log_enabled, cfg.history_full_action, values);
}

bool saveWeather(StorageManager &storage, WeatherManager &weather, bool enabled, const String *new_api_key,
                 const StorageManager::WeatherLocation *location) {
    if (!storage.saveWeatherSettings(enabled, new_api_key, location)) return false;
    const Config::StoredConfig &cfg = storage.config();
    weather.configure(cfg.weather_enabled, cfg.weather_api_key, cfg.weather_location_set, cfg.weather_lat,
                      cfg.weather_lon);
    return true;
}

bool isOn(const Config::StoredConfig &config, Switch which) {
    switch (which) {
        case Switch::HistoryLog: return config.history_log_enabled;
        case Switch::CardFullStop: return config.history_full_action == StorageHealth::FullAction::StopRecording;
        case Switch::ChartBand: return config.charts.band_enabled;
        case Switch::ChartMonth: return config.charts.month_enabled;
        case Switch::ChartYear: return config.charts.year_enabled;
        case Switch::ChartLifetime: return config.charts.lifetime_enabled;
        case Switch::ChartAxis: return config.charts.axis_enabled;
        case Switch::ChartFullScreen: return config.charts.fullscreen_enabled;
        case Switch::ChartDerived: return config.charts.derived_enabled;
        case Switch::Weather: return config.weather_enabled;
    }
    return false;
}

Result set(const Targets &targets, Switch which, bool on) {
    const Config::StoredConfig &cfg = targets.storage.config();
    ChartsSettings::Values charts = cfg.charts;
    switch (which) {
        case Switch::HistoryLog:
            return saveHistory(targets.storage, targets.history, targets.card_ready, on,
                               cfg.history_full_action);
        case Switch::CardFullStop:
            return saveHistory(targets.storage, targets.history, targets.card_ready,
                               cfg.history_log_enabled,
                               on ? StorageHealth::FullAction::StopRecording
                                  : StorageHealth::FullAction::AutoDelete);
        case Switch::ChartBand: charts.band_enabled = on; break;
        case Switch::ChartMonth: charts.month_enabled = on; break;
        case Switch::ChartYear: charts.year_enabled = on; break;
        case Switch::ChartLifetime: charts.lifetime_enabled = on; break;
        case Switch::ChartAxis: charts.axis_enabled = on; break;
        case Switch::ChartFullScreen: charts.fullscreen_enabled = on; break;
        case Switch::ChartDerived: charts.derived_enabled = on; break;
        case Switch::Weather:
            return saveWeather(targets.storage, targets.weather, on, nullptr, nullptr) ? Result::Saved
                                                                                        : Result::SaveFailed;
    }
    return saveCharts(targets.storage, targets.history, targets.card_ready, charts);
}

}  // namespace FeatureSettings
