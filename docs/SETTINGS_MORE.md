# MORE settings page (device)

The Settings screen's header has a **MORE ›** button between the title and the
LOG pill. It opens a second settings page with on-device switches for the
optional features. Every switch is off by default, and nothing on the owner's
Settings grid moved.

| Switch | Stored setting | Web page |
|---|---|---|
| HISTORY LOG | `history.log_enabled` (applies at the next start; the page shows "Restart to start or stop the history log." until then) | System tab, SD history |
| CARD FULL: DELETE OLD / STOP LOG | `history.full_action` (`auto_delete` / `stop_recording`; tap to swap, applied at once) | System tab, SD history |
| MIN/MAX BAND | `charts.band_enabled` | System tab, Device Charts |
| MONTH VIEW, YEAR VIEW, LIFETIME VIEW | `charts.month_enabled`, `charts.year_enabled`, `charts.lifetime_enabled` | System tab, Device Charts |
| SCALE + TAGS | `charts.axis_enabled` (value scale and MAX/MIN/NOW tags on their points, [CHARTS_HISTORY.md](CHARTS_HISTORY.md), "Value axis") | System tab, Device Charts |
| FULL SCREEN | `charts.fullscreen_enabled` (arrow on the sensor charts that grows the chart to the whole screen under the top bar, [CHARTS_HISTORY.md](CHARTS_HISTORY.md), "Full-screen chart") | System tab, Device Charts |
| WEATHER SERVICE | `weather.enabled` (the check starts or stops at once) | Outdoor Weather |

- One source of truth: the page and the web handlers both save through
  `src/modules/FeatureSettings.{h,cpp}` (`saveHistory`, `saveCharts`,
  `saveWeather`, and `set`/`isOn` for the page), which call the same
  `StorageManager` save and apply the same side effects (the card-full action to
  the running history, the weather manager reconfigured).
- A switch saves as soon as it is tapped. If the save fails it is logged
  (`SettingsMore`) and the switch shows the stored value again.
- The Month, Year and Lifetime views are drawn from the history log, so they
  change together (`FeatureSettings`, on the page and the web page alike):
  - turning on a view also turns on HISTORY LOG (one save; the restart note
    then shows, since the log starts at the next start);
  - turning off HISTORY LOG also turns off the three views;
  - turning on HISTORY LOG or a view needs a ready SD card
    (`LongHistory::cardReady()`, the SD card manager's `isReady()`). Without
    one nothing is saved, the switch stays off, and the note beside the history
    switches says "An SD card is required first. Insert one and try again."
    (`MsgMoreCardRequired`). That note replaces the restart note until a switch
    saves or the page is opened again. Turning things off and the other switches
    work without a card.
- The page re-reads the stored settings whenever its data refreshes, so a change
  made on the web page meanwhile shows up.
- Web page only: the weather API key and location, and the multi-sensor chart
  switch.
- The device's restart note compares the saved log switch with whether the
  long-term history is running (`LongHistory::enabled()`); the web page compares
  it with whether the history was started at boot. They differ only when the log
  was on at boot but could not attach (logged at boot).

Host tests: `test/test_feature_settings` (a switch set through the page's
function shows on the web page's GET, and a web POST shows on the page), plus
the renders in `tools/tests/lvgl9_ui/ui_check.cpp` (screens 21, 22 and 23, the
last with the SD-card-required note; every language's texts fit).
