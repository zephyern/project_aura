// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "modules/FeatureSettings.h"

#include "modules/LongHistory.h"
#include "modules/WeatherManager.h"

namespace FeatureSettings {

bool saveHistory(StorageManager &storage, LongHistory *running, bool log_enabled,
                 StorageHealth::FullAction full_action) {
    if (!storage.saveHistorySettings(log_enabled, full_action)) return false;
    if (running) running->setFullAction(full_action);
    return true;
}

bool historyRestartRequired(const Config::StoredConfig &config, bool log_running) {
    return config.history_log_enabled != log_running;
}

bool saveCharts(StorageManager &storage, const ChartsSettings::Values &values) {
    return storage.saveChartsSettings(values);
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

bool set(const Targets &targets, Switch which, bool on) {
    const Config::StoredConfig &cfg = targets.storage.config();
    ChartsSettings::Values charts = cfg.charts;
    switch (which) {
        case Switch::HistoryLog:
            return saveHistory(targets.storage, targets.running_history, on, cfg.history_full_action);
        case Switch::CardFullStop:
            return saveHistory(targets.storage, targets.running_history, cfg.history_log_enabled,
                               on ? StorageHealth::FullAction::StopRecording
                                  : StorageHealth::FullAction::AutoDelete);
        case Switch::ChartBand: charts.band_enabled = on; break;
        case Switch::ChartMonth: charts.month_enabled = on; break;
        case Switch::ChartYear: charts.year_enabled = on; break;
        case Switch::ChartLifetime: charts.lifetime_enabled = on; break;
        case Switch::ChartAxis: charts.axis_enabled = on; break;
        case Switch::ChartFullScreen: charts.fullscreen_enabled = on; break;
        case Switch::Weather: return saveWeather(targets.storage, targets.weather, on, nullptr, nullptr);
    }
    return saveCharts(targets.storage, charts);
}

}  // namespace FeatureSettings
