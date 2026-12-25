// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "modules/FeatureSettings.h"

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

// The one save behind saveHistory and saveCharts.
Result save(StorageManager &storage, LongHistory *running, bool card_ready, bool log_enabled,
            StorageHealth::FullAction full_action, const ChartsSettings::Values &charts) {
    if (!card_ready && turnsOnCardUse(storage.config(), log_enabled, charts)) return Result::CardRequired;
    if (!storage.saveHistoryAndCharts(log_enabled, full_action, charts)) return Result::SaveFailed;
    if (running) running->setFullAction(full_action);
    return Result::Saved;
}

}  // namespace

bool usesHistoryLog(const ChartsSettings::Values &charts) {
    for (bool ChartsSettings::Values::*range : kLogRanges) {
        if (charts.*range) return true;
    }
    return false;
}

Result saveHistory(StorageManager &storage, LongHistory *running, bool card_ready, bool log_enabled,
                   StorageHealth::FullAction full_action) {
    ChartsSettings::Values charts = storage.config().charts;
    if (!log_enabled) {
        for (bool ChartsSettings::Values::*range : kLogRanges) charts.*range = false;
    }
    return save(storage, running, card_ready, log_enabled, full_action, charts);
}

bool historyRestartRequired(const Config::StoredConfig &config, bool log_running) {
    return config.history_log_enabled != log_running;
}

Result saveCharts(StorageManager &storage, bool card_ready, const ChartsSettings::Values &values) {
    const Config::StoredConfig &cfg = storage.config();
    const bool log_enabled = cfg.history_log_enabled || usesHistoryLog(values);
    // The card-full action is unchanged, so the running history needs nothing.
    return save(storage, nullptr, card_ready, log_enabled, cfg.history_full_action, values);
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
        case Switch::Weather: return config.weather_enabled;
    }
    return false;
}

Result set(const Targets &targets, Switch which, bool on) {
    const Config::StoredConfig &cfg = targets.storage.config();
    ChartsSettings::Values charts = cfg.charts;
    switch (which) {
        case Switch::HistoryLog:
            return saveHistory(targets.storage, targets.running_history, targets.card_ready, on,
                               cfg.history_full_action);
        case Switch::CardFullStop:
            return saveHistory(targets.storage, targets.running_history, targets.card_ready,
                               cfg.history_log_enabled,
                               on ? StorageHealth::FullAction::StopRecording
                                  : StorageHealth::FullAction::AutoDelete);
        case Switch::ChartBand: charts.band_enabled = on; break;
        case Switch::ChartMonth: charts.month_enabled = on; break;
        case Switch::ChartYear: charts.year_enabled = on; break;
        case Switch::ChartLifetime: charts.lifetime_enabled = on; break;
        case Switch::ChartAxis: charts.axis_enabled = on; break;
        case Switch::ChartFullScreen: charts.fullscreen_enabled = on; break;
        case Switch::Weather:
            return saveWeather(targets.storage, targets.weather, on, nullptr, nullptr) ? Result::Saved
                                                                                        : Result::SaveFailed;
    }
    return saveCharts(targets.storage, targets.card_ready, charts);
}

}  // namespace FeatureSettings
