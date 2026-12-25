# PR preview images (fork only)

This branch holds only the preview pictures linked from this fork's pull requests.
It has no code, is not meant for the upstream repository, and is never merged.

The pictures are drawn offline with LVGL from each PR's own generated screens and
its own chart helpers (`ChartPlot`, `ChartBand`), on made-up readings. Charts show a
stand-in for the firmware's drawing code, so axis tick labels are left out. Nothing
here was photographed on a real panel.

| File | Feature |
|---|---|
| `glyphs-before-after.png` | The en dash and single angle quotes in the 18 px font |
| `sd-alerts-alert-bar-states.png` | The alert bar's SD card history lines |
| `sd-alerts-main-screen-card-full.png` | Main screen with "SD card full" |
| `sd-alerts-main-screen-low-space.png` | Main screen with "about 12 days left" |
| `band-24h-before-after.png`, `band-24h-zoom.png` | Faded min/max band on the 24h chart |
| `month-hourly-band.png` | Month chart with an hourly band |
| `month-daily-band.png` | Month chart with a daily low/high band |
| `month-daily-steps-20261224.png` | Month chart with the daily low/high band in day-wide steps |
| `year-chart.png` | Year chart |
| `lifetime-chart.png` | Lifetime chart |
| `multi-sensor-chart.png` | Full-screen multi-sensor chart |
| `split-card-before-after.png`, `split-card-states.png`, `split-card-weather-on.png` | Indoor/outdoor split temperature card |
| `split-card-chart-24h.png`, `split-card-chart-month.png` | Temperature chart with the outdoor line |
| `more-settings-header.png`, `more-settings-with-pill.png`, `more-page.png` | The MORE settings page |
| `chart-hold-hint.png` | "Hold chart to compare" hint after a tap on a chart |
| `year-chart-every-second-month.png` | Year chart labels on every second month, before and after |
| `value-axis-24h-before-after.png`, `value-axis-month-before-after.png`, `value-axis-two-line-before-after.png` | Value labels and pinned MAX/MIN/NOW tags on the sensor charts |
| `value-axis-24h-tags-clear-before-after.png`, `value-axis-month-tags-clear-before-after.png`, `value-axis-two-line-tags-clear-before-after.png` | MAX/MIN/NOW tags kept off the line with solid backgrounds, before and after |
| `hold-hint-clear-of-tags-before-after.png` | "Hold chart to compare" hint and the MAX tag kept apart, before and after |
| `lifetime-labels-before-after.png` | Lifetime chart labels, one per period with no skips, before and after |
| `value-axis-24h-tight-scale-before-after.png`, `value-axis-month-tight-scale-before-after.png`, `value-axis-two-line-tight-scale-before-after.png`, `hold-hint-tight-scale-before-after.png` | Value scale fitted to the data again, tags moved to where they fit (past the grid if need be), before and after |
| `axis-switch-chart-off-vs-on.png`, `axis-switch-two-line-off-vs-on.png`, `axis-switch-hint-off-vs-on.png` | Chart value scale and pinned tags switch: off (stock) vs on |
| `axis-switch-more-page.png`, `axis-switch-web.png` | The SCALE + TAGS switch on the MORE page and the web page |
| `axis-switch-pm05-low-readings.png` | PM0.5 chart with low readings: switched-on scale before vs after fitting the readings, and the stock scale |
| `history-live-switch-web.png` | History log and Month/Year/Lifetime on the web page: no SD card, card in (log turned on with the view), history busy |
