// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <Arduino.h>

#include "config/AppConfig.h"
#include "modules/StorageManager.h"

class LongHistory;
class WeatherManager;

// Saving the optional feature switches (history log, card-full action, chart
// band and long ranges, weather). The web page handlers and the on-device
// MORE settings page both call these, so a switch flipped in either place
// lands in the same stored setting with the same side effects.
namespace FeatureSettings {

// history.log_enabled / history.full_action. `running` is the long-term
// history when it is running (nullptr otherwise); the card-full action is
// applied to it at once, the log switch only at the next start.
bool saveHistory(StorageManager &storage, LongHistory *running, bool log_enabled,
                 StorageHealth::FullAction full_action);

// True when the saved history log switch differs from what is running, so
// a restart is needed for it to take effect.
bool historyRestartRequired(const Config::StoredConfig &config, bool log_running);

// charts.* switches; the charts read the stored values when they draw.
bool saveCharts(StorageManager &storage, const ChartsSettings::Values &values);

// weather.enabled plus, when not null, a new API key or location; the weather
// manager is reconfigured from the saved values at once.
bool saveWeather(StorageManager &storage, WeatherManager &weather, bool enabled, const String *new_api_key,
                 const StorageManager::WeatherLocation *location);

// The switches on the device's MORE settings page, each one stored setting.
// CardFullStop is history.full_action: on = stop_recording, off = auto_delete
// (the default).
enum class Switch : uint8_t {
    HistoryLog,
    CardFullStop,
    ChartBand,
    ChartMonth,
    ChartYear,
    ChartLifetime,
    ChartAxis,
    ChartFullScreen,
    Weather,
};

// What a switch change touches besides the stored settings.
struct Targets {
    StorageManager &storage;
    LongHistory *running_history;  // nullptr when the long-term history is not running
    WeatherManager &weather;
};

bool isOn(const Config::StoredConfig &config, Switch which);

// Saves `which` = `on`, keeping every other setting, through the same save
// function the web page uses for that setting. False (nothing changed) if the
// save failed.
bool set(const Targets &targets, Switch which, bool on);

}  // namespace FeatureSettings
