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
//
// The Month, Year and Lifetime chart ranges are drawn from the history log on
// the SD card, so the log and those ranges change together:
// - turning on a range also turns on the log;
// - turning off the log also turns off the ranges;
// - turning on the log or a range needs a ready SD card. Without one nothing
//   is saved and the result is CardRequired, so the page can say so.
// Each change is one save of all of it. The log switch applies at once: the
// long-term history (LongHistory) starts or stops right after the save. If it
// cannot, the save is undone. The upstream daily history always runs and is
// not touched by any of this.
namespace FeatureSettings {

enum class Result : uint8_t {
    Saved,
    CardRequired,  // the change turns on the log or a range and no SD card is ready
    SaveFailed,    // the config file could not be written; nothing changed
    LogBusy,       // the history was busy (a clear running) and could not switch; nothing changed
    LogUnavailable,  // the history log could not start on this device (logged at start); nothing changed
};

// The text the web API returns with CardRequired.
constexpr const char *kCardRequiredMessage =
    "An SD card is required first: the history log and the Month, Year and Lifetime views are saved on it. "
    "Insert a card, then try again.";
// The texts the web API returns with LogBusy and LogUnavailable.
constexpr const char *kLogBusyMessage =
    "The history is busy (a clear is running), so the history log was not switched. Nothing was changed. "
    "Try again in a moment.";
constexpr const char *kLogUnavailableMessage =
    "The history log could not start on this device (see the device log). Nothing was changed.";

// True when any of the Month, Year or Lifetime ranges is on.
bool usesHistoryLog(const ChartsSettings::Values &charts);

// history.log_enabled / history.full_action, both applied at once through
// `history`. Turning the log off also turns off the Month, Year and Lifetime
// ranges.
Result saveHistory(StorageManager &storage, LongHistory &history, bool card_ready, bool log_enabled,
                   StorageHealth::FullAction full_action);

// charts.* switches; the charts read the stored values when they draw. When
// a Month, Year or Lifetime range is on, the history log is saved on too and
// started through `history`.
Result saveCharts(StorageManager &storage, LongHistory &history, bool card_ready,
                  const ChartsSettings::Values &values);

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
// that setting, keeping every other setting except the ones tied to it
// above. Anything but Saved means nothing changed.
Result set(const Targets &targets, Switch which, bool on);

}  // namespace FeatureSettings
