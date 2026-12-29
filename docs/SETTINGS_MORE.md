# MORE settings page (device)

The Settings screen's header has a **MORE ›** button between the title and the
LOG pill. It opens a second settings page with on-device switches for the
optional features. Every switch is off by default, and nothing on the owner's
Settings grid moved.

| Switch | Stored setting | Web page |
|---|---|---|
| LONG-TERM HISTORY | `history.log_enabled`: the history log on the SD card and the Month, Year and Lifetime buttons on every sensor chart (starts or stops at once, [LONG_HISTORY.md](LONG_HISTORY.md)) | System tab, SD history |
| CARD FULL: DELETE OLD / STOP LOG | `history.full_action` (`auto_delete` / `stop_recording`; tap to swap, applied at once) | System tab, SD history |
| MIN/MAX BAND | `charts.band_enabled` | System tab, Device Charts |
| SCALE + TAGS | `charts.axis_enabled` (value scale and MAX/MIN/NOW tags on their points, [CHARTS_HISTORY.md](CHARTS_HISTORY.md), "Value axis") | System tab, Device Charts |
| FULL SCREEN | `charts.fullscreen_enabled` (arrow on the sensor charts that grows the chart to the whole screen under the top bar, [CHARTS_HISTORY.md](CHARTS_HISTORY.md), "Full-screen chart") | System tab, Device Charts |
| DP AH MR AQI CHARTS | `charts.derived_enabled` (charts on the dew point, absolute humidity, mold risk and AQI pages, [CHARTS_HISTORY.md](CHARTS_HISTORY.md), "Derived readings") | System tab, Device Charts |
| WEATHER SERVICE | `weather.enabled` (the check starts or stops at once) | Outdoor Weather |

- One source of truth: the page and the web handlers both save through
  `src/modules/FeatureSettings.{h,cpp}` (`saveHistory`, `saveCharts`,
  `saveWeather`, and `set`/`isOn` for the page), which call the same
  `StorageManager` save and apply the same side effects (the history log started
  or stopped at once through `LongHistory::setEnabled`, the card-full action, the
  weather manager reconfigured). The upstream daily history always runs and is not
  switched ([LONG_HISTORY.md](LONG_HISTORY.md)).
- A switch saves as soon as it is tapped. If the save fails it is logged
  (`SettingsMore`) and the switch shows the stored value again.
- LONG-TERM HISTORY is one switch for two things, since the Month, Year and
  Lifetime charts are drawn from the history log: on, the log writes and the
  three buttons show on every sensor chart; off, neither, exactly as upstream.
  There are no separate Month, Year or Lifetime switches.
- Turning LONG-TERM HISTORY on needs a ready SD card
  (`LongHistory::cardReady()`, the SD card manager's `isReady()`). Without one
  nothing is saved, the switch stays off, and the note beside the history
  switches says "An SD card is required first. Insert one and try again."
  (`MsgMoreCardRequired`). The note stays until a switch saves or the page is
  opened again. Turning it off and the other switches work without a card.
- The chart switches (MIN/MAX BAND, SCALE + TAGS, FULL SCREEN, DP AH MR AQI
  CHARTS) sit in one row under CHARTS.
- When the log cannot be switched, nothing is saved, the switch goes back and the
  same note says why: "The history is busy. Try again in a moment."
  (`MsgMoreLogBusy`, a clear is running) or "The history log could not start. See
  the device log." (`MsgMoreLogFailed`). The log-failed note also shows when the
  log is saved on but not running (`log_failed` on the web page).
- The page re-reads the stored settings whenever its data refreshes, so a change
  made on the web page meanwhile shows up.
- Web page only: the weather API key and location, and the multi-sensor chart
  switch.
Host tests: `test/test_feature_settings` (a switch set through the page's
function shows on the web page's GET, and a web POST shows on the page; the log
on, off and on again live; busy and could-not-start refusals) and
`test/test_daily_histories_together` (both histories write the card without
interleaving), plus the renders in `tools/tests/lvgl9_ui/ui_check.cpp` (screens 21 to 24, 23
with the SD-card-required note and 24 with the history-busy note; every
language's texts fit).
