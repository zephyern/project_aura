// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

// The MORE settings page: on-device switches for the optional features
// (history log, card-full action, chart band, long ranges, value scale and
// full-screen chart, weather).
// Each switch saves through FeatureSettings, the same functions the web page
// handlers use, so the device and the web page change one stored setting.
// The weather API key and location stay on the web page.
// Turning on the history log or a Month, Year or Lifetime view needs an SD
// card; without one the switch stays off and the note beside the history
// switches says a card is required. The log starts and stops at once; when
// it cannot (busy, or it could not start at all) the switch goes back and the
// same note says why.

#include "ui/UiController.h"

#include <stdint.h>

#include "core/Logger.h"
#include "modules/LongHistory.h"
#include "ui/UiText.h"
#include "ui/ui.h"

namespace {

constexpr const char *kTag = "SettingsMore";

}  // namespace

const UiController::MoreSwitch UiController::kMoreSwitches[] = {
    {&objects_t::btn_more_history_log, FeatureSettings::Switch::HistoryLog},
    {&objects_t::btn_more_chart_band, FeatureSettings::Switch::ChartBand},
    {&objects_t::btn_more_month, FeatureSettings::Switch::ChartMonth},
    {&objects_t::btn_more_year, FeatureSettings::Switch::ChartYear},
    {&objects_t::btn_more_lifetime, FeatureSettings::Switch::ChartLifetime},
    {&objects_t::btn_more_chart_axis, FeatureSettings::Switch::ChartAxis},
    {&objects_t::btn_more_chart_full, FeatureSettings::Switch::ChartFullScreen},
    {&objects_t::btn_more_chart_derived, FeatureSettings::Switch::ChartDerived},
    {&objects_t::btn_more_weather, FeatureSettings::Switch::Weather},
};
const size_t UiController::kMoreSwitchCount = sizeof(kMoreSwitches) / sizeof(kMoreSwitches[0]);

void UiController::on_settings_more_event_cb(lv_event_t *e) { if (instance_) instance_->on_settings_more(e); }
void UiController::on_settings_more_back_event_cb(lv_event_t *e) {
    if (instance_) instance_->on_settings_more_back(e);
}
void UiController::on_more_switch_event_cb(lv_event_t *e) { if (instance_) instance_->on_more_switch(e); }
void UiController::on_more_card_full_event_cb(lv_event_t *e) { if (instance_) instance_->on_more_card_full(e); }

FeatureSettings::Targets UiController::feature_targets() {
    return FeatureSettings::Targets{storage, longHistory, weatherManager, longHistory.cardReady()};
}

void UiController::on_settings_more(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    more_note_ = MoreNote::None;
    pending_screen_id = SCREEN_ID_PAGE_SETTINGS_MORE;
}

void UiController::on_settings_more_back(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    pending_screen_id = SCREEN_ID_PAGE_SETTINGS;
}

void UiController::on_more_switch(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_VALUE_CHANGED) return;
    lv_obj_t *btn = static_cast<lv_obj_t *>(lv_event_get_target(e));
    const auto which = static_cast<FeatureSettings::Switch>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(e)));
    const bool on = lv_obj_has_state(btn, LV_STATE_CHECKED);
    note_more_result(FeatureSettings::set(feature_targets(), which, on), static_cast<unsigned>(which));
    // Always show what is stored, so a refused or failed save puts the switch back.
    sync_settings_more();
}

void UiController::on_more_card_full(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    const FeatureSettings::Switch which = FeatureSettings::Switch::CardFullStop;
    const bool on = !FeatureSettings::isOn(storage.config(), which);
    note_more_result(FeatureSettings::set(feature_targets(), which, on), static_cast<unsigned>(which));
    sync_settings_more();
}

void UiController::note_more_result(FeatureSettings::Result result, unsigned which) {
    switch (result) {
        case FeatureSettings::Result::Saved:
            more_note_ = MoreNote::None;
            return;
        case FeatureSettings::Result::CardRequired:
            LOGW(kTag, "switch %u needs an SD card; none is ready", which);
            more_note_ = MoreNote::CardRequired;
            return;
        case FeatureSettings::Result::SaveFailed:
            LOGE(kTag, "failed to save switch %u", which);
            return;
        case FeatureSettings::Result::LogBusy:
            LOGW(kTag, "switch %u: the history is busy, the log was not switched", which);
            more_note_ = MoreNote::LogBusy;
            return;
        case FeatureSettings::Result::LogUnavailable:
            LOGE(kTag, "switch %u: the history log could not start", which);
            more_note_ = MoreNote::LogFailed;
            return;
    }
}

void UiController::sync_settings_more() {
    const Config::StoredConfig &cfg = storage.config();
    for (size_t i = 0; i < kMoreSwitchCount; ++i) {
        lv_obj_t *btn = objects.*kMoreSwitches[i].button;
        if (!btn) continue;
        if (FeatureSettings::isOn(cfg, kMoreSwitches[i].which)) {
            lv_obj_add_state(btn, LV_STATE_CHECKED);
        } else {
            lv_obj_clear_state(btn, LV_STATE_CHECKED);
        }
    }
    if (objects.label_btn_more_card_full) {
        safe_label_set_text(objects.label_btn_more_card_full,
                            FeatureSettings::isOn(cfg, FeatureSettings::Switch::CardFullStop)
                                ? UiText::LabelMoreCardFullStop()
                                : UiText::LabelMoreCardFullDelete());
    }
    if (objects.label_more_restart) {
        // One note beside the history switches: why the last switch was
        // refused, else whether the saved log is on but could not start.
        const char *note = nullptr;
        switch (more_note_) {
            case MoreNote::CardRequired:
                note = UiText::MsgMoreCardRequired();
                break;
            case MoreNote::LogBusy:
                note = UiText::MsgMoreLogBusy();
                break;
            case MoreNote::LogFailed:
                note = UiText::MsgMoreLogFailed();
                break;
            case MoreNote::None:
                if (cfg.history_log_enabled && !longHistory.enabled()) note = UiText::MsgMoreLogFailed();
                break;
        }
        if (note) {
            safe_label_set_text(objects.label_more_restart, note);
            lv_obj_clear_flag(objects.label_more_restart, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(objects.label_more_restart, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

void UiController::update_settings_more_texts() {
    if (objects.label_more_title) safe_label_set_text(objects.label_more_title, UiText::LabelMoreTitle());
    if (objects.label_btn_more_back) safe_label_set_text(objects.label_btn_more_back, UiText::LabelDiagBack());
    if (objects.label_more_history_caption) {
        safe_label_set_text(objects.label_more_history_caption, UiText::LabelMoreHistoryCaption());
    }
    if (objects.label_btn_more_history_log) {
        safe_label_set_text(objects.label_btn_more_history_log, UiText::LabelMoreHistoryLog());
    }
    if (objects.label_more_charts_caption) {
        safe_label_set_text(objects.label_more_charts_caption, UiText::LabelMoreChartsCaption());
    }
    if (objects.label_btn_more_chart_band) {
        safe_label_set_text(objects.label_btn_more_chart_band, UiText::LabelMoreChartBand());
    }
    if (objects.label_btn_more_month) safe_label_set_text(objects.label_btn_more_month, UiText::LabelMoreMonth());
    if (objects.label_btn_more_year) safe_label_set_text(objects.label_btn_more_year, UiText::LabelMoreYear());
    if (objects.label_btn_more_lifetime) {
        safe_label_set_text(objects.label_btn_more_lifetime, UiText::LabelMoreLifetime());
    }
    if (objects.label_btn_more_chart_axis) {
        safe_label_set_text(objects.label_btn_more_chart_axis, UiText::LabelMoreChartAxis());
    }
    if (objects.label_btn_more_chart_full) {
        safe_label_set_text(objects.label_btn_more_chart_full, UiText::LabelMoreChartFull());
    }
    if (objects.label_btn_more_chart_derived) {
        safe_label_set_text(objects.label_btn_more_chart_derived, UiText::LabelMoreChartDerived());
    }
    if (objects.label_btn_more_weather) safe_label_set_text(objects.label_btn_more_weather, UiText::LabelMoreWeather());
    if (objects.label_more_web_only) safe_label_set_text(objects.label_more_web_only, UiText::MsgMoreWebOnly());
    sync_settings_more();
}
