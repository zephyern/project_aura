// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <Arduino.h>

#include "config/AppConfig.h"
#include "modules/StorageManager.h"

class LongHistory;
class WeatherManager;

// Saving the optional feature switches (long-term history, card-full action,
// chart switches, weather). The web page handlers and the on-device MORE
// settings page both call these, so a switch flipped in either place lands in
// the same stored setting with the same side effects.
//
// Long-term history (history.log_enabled) is one setting for two things: the
// history log on the SD card and the Month, Year and Lifetime chart buttons
// drawn from it. On: the log writes and the buttons show; off: neither, as
// upstream. Turning it on needs a ready SD card. Without one nothing is saved
// and the result is CardRequired, so the page can say so. The switch applies
// at once: the long-term history (LongHistory) starts or stops right after the
// save. If it cannot, the save is undone. The upstream daily history always
// runs and is not touched by any of this.
namespace FeatureSettings {

enum class Result : uint8_t {
    Saved,
    CardRequired,  // the change turns on long-term history and no SD card is ready
    SaveFailed,    // the config file could not be written; nothing changed
    LogBusy,       // the history was busy (a clear running) and could not switch; nothing changed
    LogUnavailable,  // the history log could not start on this device (logged at start); nothing changed
};

// The text the web API returns with CardRequired.
constexpr const char *kCardRequiredMessage =
    "An SD card is required first: long-term history (the Month, Year and Lifetime charts) is saved on it. "
    "Insert a card, then try again.";
// The texts the web API returns with LogBusy and LogUnavailable.
constexpr const char *kLogBusyMessage =
    "The history is busy (a clear is running), so the history log was not switched. Nothing was changed. "
    "Try again in a moment.";
constexpr const char *kLogUnavailableMessage =
    "The history log could not start on this device (see the device log). Nothing was changed.";

// history.log_enabled / history.full_action, both applied at once through
// `history`.
Result saveHistory(StorageManager &storage, LongHistory &history, bool card_ready, bool log_enabled,
                   StorageHealth::FullAction full_action);

// charts.* switches; the charts read the stored values when they draw.
Result saveCharts(StorageManager &storage, const ChartsSettings::Values &values);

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
    ChartAxis,
    ChartFullScreen,
    ChartDerived,
    Weather,
};

// What a switch change touches besides the stored settings.
struct Targets {
    StorageManager &storage;
    LongHistory &history;          // the history log, started or stopped at once
    WeatherManager &weather;
    bool card_ready;               // the SD card is mounted and usable now
};

bool isOn(const Config::StoredConfig &config, Switch which);

// Saves `which` = `on` through the same save function the web page uses for
// that setting, keeping every other setting. Anything but Saved means nothing
// changed.
Result set(const Targets &targets, Switch which, bool on);

}  // namespace FeatureSettings
