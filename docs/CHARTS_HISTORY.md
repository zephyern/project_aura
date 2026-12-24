# Device chart features

Status: being built as a stack of small pull requests. Every feature here is optional and
ships **off**; nothing changes on the device until its setting is turned on. This file
grows with each pull request in the stack.

The sensor charts on the device's info screen draw the five-minute history
([FIVE_MINUTE_HISTORY.md](FIVE_MINUTE_HISTORY.md)). The longer ranges added later in this
stack read the long-term SD history ([LONG_HISTORY.md](LONG_HISTORY.md)).

## Settings

All chart settings live in one `charts` section of the stored config. The single list of
keys is `ChartsSettings::kFields` in `src/config/ChartsSettings.h`; the config loader, the
saver and the web API all walk that list, so a new setting is one new row there.

| Key | Default | What it turns on |
| --- | --- | --- |
| `band_enabled` | `false` | Faded min/max band on the 1h/3h/24h charts |
| `month_enabled` | `false` | Month range on every sensor chart |

- A key missing from the stored config keeps its default (off), like every other setting.
- `StorageManager::saveChartsSettings` saves the whole section; when the save fails it puts
  the previous values back, logs `failed to persist chart settings` and returns false.
- A saved change applies at the next chart refresh (within about five seconds); no restart.

### Web API

`GET /api/charts/settings` returns `{"success":true, <every key>}`.

`POST /api/charts/settings` takes a JSON object with **every** key and nothing else, each
`true` or `false`. Anything else is refused with HTTP 400 and an error that names the
problem and lists the accepted keys, for example
`Unknown field: bands (fields: band_enabled)` or `Missing field: band_enabled (fields: ...)`.
During a firmware update it answers 503. A failed save answers 500. On success it returns
the saved values in the same shape as the GET.

The dashboard's System tab has a **Device Charts** group with one checkbox per setting and
a **Save chart settings** button. There is no switch on the device itself.

Host tests: `test/test_web_charts_settings_api_utils`, `test/test_storage_manager_save`
(save, reload, rollback), `test/test_web_route_registry`,
`scripts/tests/dashboard-sd-recovery.test.mjs` (dashboard save/load).

## Faded min/max band (`band_enabled`)

With the setting on, the 1h, 3h and 24h charts draw, under the line, a faded band from the
lowest to the highest reading inside each five-minute interval. The band is the line's own
colour at 40 % opacity (`kChartBandOpa`), so it reads as part of the same series and keeps
the zone colours behind it visible.

- Each five-minute entry already stores its exact low and high (`ChartsHistory::Entry`
  `minimum`/`maximum`). Only full summaries carry them: an entry migrated from the old
  snapshot format has a mean but no range (`ChartsHistory::metricHasRange`), so it shows on
  the line but leaves a gap in the band. The band never invents a range.
- The band breaks wherever the line breaks: a missing interval, a value that is not finite,
  or (for sensors whose values cannot be negative) a negative value, at either end.
- With the band on, the Y axis grows to fit the band as well as the line, so the band is
  never cut off. The MIN/NOW/MAX labels still show the line's values.
- Temperature and pressure go through the same unit conversion as the line (°C/°F,
  hPa/inHg).

How it is built:

- `src/ui/ChartPlot.{h,cpp}` turns history samples into chart values for the line and the
  band in one place: the unit conversion, the point scale and the non-negative rule are
  shared, so the two cannot disagree. Every sensor chart, pressure included, now uses this
  one path (pressure had its own copy of the loop before).
- `src/ui/ChartBand.{h,cpp}` turns band points into filled rectangles. It maps positions
  and values to pixels exactly as LVGL's line chart does (`lv_chart.c`,
  `draw_series_line`: `x = (w * i) / (count - 1)`, values clamped to the axis range), joins
  neighbouring points by straight lines like the chart line, takes the union of all spans
  that fall in the same pixel column, and merges equal neighbouring columns into one
  rectangle. Band points may lie beyond the line's first or last point (a long range whose
  band slots are finer than its line slots); the band is cut at the chart's first and last
  pixel column, as LVGL clips the line. It reports `Drawn`, `Empty`, `BadFrame` or `BadPoint`; the UI logs the last two
  as an error, once per chart refresh.
- `UiController` keeps one transparent overlay object, placed directly below the visible
  chart (above the zone colours, below the chart's own background tint, grid and line) and
  sized to it. Its draw callback reads the chart's current axis range and series colour and
  fills the rectangles with `lv_draw_fill`.

Host tests: `test/test_chart_band` (LVGL mapping, interpolation, gaps, crowded columns,
bad input), `test/test_chart_plot` (scaling, conversion, filters, scale widening, entries
without a range), `test/test_charts_history` (`metricValid`, `metricHasRange`).

Not verified on hardware: how readable the band is on the real panels (4.3" and 7"); the
opacity may need tuning after a look on a device.

### On the web dashboard

The dashboard's Charts tab follows the same `band_enabled` setting. It reads the saved
settings once (`GET /api/charts/settings`, the same read as the System tab) and again after
every save there. With the band on it asks `GET /api/charts` with `stats=1`, which already
returns each interval's `min` and `max` (null for a legacy snapshot or a gap), and every line
gets a band in its own colour at 40 % opacity under it. The rules are the device's: the band
breaks wherever the line breaks and at every interval without a range, and the scale grows
to fit the band; the min/max under each chart still show the line's values. With the band
off the page asks for and draws exactly what it did before. If the settings cannot be read,
the Charts tab says so in red and draws nothing.

Tests: `scripts/tests/dashboard-chart-band.test.mjs`.

### Existing solutions checked

- LVGL 9.6 `lv_chart` (bundled, and the docs at
  <https://lvgl.io/docs/open/widgets/chart>): line, bar, stacked and scatter series only;
  no area or range series, and no way to fill between two series.
- LVGL example `examples/widgets/chart/lv_example_chart_area_gradient.c`: fills the area
  *under* one line through draw-task events. It does not fill between two values, and it
  hooks every draw task of the chart, so it was used only as a reference for the draw API.
- The "two filled series" trick used by general charting tools (fill below the max line in
  the band colour, then below the min line in the background colour, e.g.
  <https://help.datylon.com/tutorials/add-reference-band-to-line-chart>): LVGL has no
  fill-below for series, and painting the background colour would erase the zone colours
  and grid under the band.
- Range-area series in other libraries (e.g. LightningChart's `AreaRangeSeries`,
  <https://lightningchart.com/js-charts/docs/features/xy/area-range/>): the right model,
  but not available for LVGL/C, so the small `ChartBand` geometry above implements it.

## Month range (`month_enabled`)

With the setting on, every range group on the info screen (all twelve sensor charts) gets a
fourth button, **Month**, after 24h. Month shows one local calendar month:

- **Line:** one point per three hours, the sample-weighted mean of the three hourly
  summaries in that slot (`HistoryAggregates::combine`, the same merge the history files
  use, so it is the exact mean of every reading, not a mean of means).
- **Band:** one flat step per local day, from the lowest to the highest reading of that
  day, taken from the daily records. Each step covers its whole day, midnight to midnight,
  so every three-hour line point of a day lies inside that day's band. The band is part of the Month view and is drawn whatever
  `band_enabled` says (that setting is about the five-minute charts).
- **Data:** the line reads the hourly files (`/aura/history/hourly/YYYY-MM.csv`, UTC hours)
  through `LongHistory::hourlyChart`, which reads every hour that starts inside the local
  month with `HourlySummary::readRange` (it already crosses the UTC month files). The band
  reads the daily files (`/aura/history/days/YYYY.csv`, local years) through
  `LongHistory::dailyChart`, every day that starts inside the local month. Both share one
  reader (`LongHistory::chartRead`: the long-term history lock, the same answers, records
  limited to the range, then the hour or day still in progress). No copy of the file logic.
- **Header:** the sensor name is replaced by the month ("October 2026", from the language's
  template and month names) between ‹ and › buttons. ‹ stops at the month of the oldest
  record (`LongHistory::firstDayKey`), › stops at the current month: there is no future
  month. An arrow that cannot move is hidden. A title too long for the space scrolls.
- **Time labels:** the day of the month under each of the seven ticks.
- **Messages instead of an empty chart:** "Long-term history is off", "No SD card – history
  off" (the log is on but no card is ready; the alert bar's own text, `MsgStorageNoCard`, so
  both say the same), "History could not be read" (after the read error is logged) and
  "Clock not set" (no trusted time, so no local month). While a web operation holds the history for a moment, the chart keeps what
  it had and retries at the next refresh.
- **Reading cost:** the month is read once and kept; it is read again only when the sensor,
  the month or (for the current month) the hour changes, never on the five-second refresh.
  The optional gas chart shows only records of the gas sensor fitted now.
- Turning the setting off while Month is on screen returns that chart to 3h.

Both grids are anchored at local midnight on the 1st (`ChartPeriod::localMonthBounds`,
which asks `mktime` and so follows daylight saving time: a fall-back month has one hour
more). Each record goes to the slot that holds its middle (`LongChartSeries::Builder`).
The band has one 24-hour slot per day (`LongChartSeries::kMonthBandSlotSeconds`): a local
day is 23 to 25 hours, but an hour of daylight saving shift cannot move a day's middle out
of its slot, so every day keeps its own step (a fall-back month's extra hour leaves one
empty slot at the end). The line has three-hour slots
(`LongChartSeries::kMonthLineSlotSeconds`) of hourly records; in a zone with a half-hour
offset the first and last line slot of a month may each miss one hour.

The band is drawn in steps (`LongChartSeries::plotStepBand`): the builder keeps each slot's
span, from the earliest start to the latest end of its records, which for a band slot is
its local day (23 to 25 hours). Each day becomes two band points with the same low and high,
at midnight before and after it; the band is flat in between and steps at midnight, and
`ChartBand` cuts it at the chart's first and last column, so the first and last day run to
the chart's edges. A day without a record leaves a gap. The line still joins its points by
straight lines, so near midnight, between the last point of one day and the first of the
next, a line segment can leave the band for a few pixels; the points themselves never do.
After a daylight saving change the three-hour slots run an hour off local midnight, so a
slot holding hours of two days has a mean of both and is not tied to one day's band. In a
month whose last three-hour slot is partial (a fall-back month, 721 hours) the line's last
point sits after midnight at the month's end and the band stops a pixel or two short of the
right edge.

How it is built:

- `src/ui/ChartPeriod.{h,cpp}`: month numbering, the ‹ › limits (`Navigator`), local month
  and year bounds, and the title template (`{month}` and `{year}` exactly once each).
- `src/ui/LongChartSeries.{h,cpp}`: puts history records on a regular grid of slots and
  hands the slots to `ChartPlot` as samples, so the line, band, unit conversion and axis
  code are the ones the short charts use. It names the Month slot sizes, and its `Feed`
  hands the records of one chart read to the line, the band or both.
- `src/ui/UiControllerLongCharts.cpp`: one table (`UiController::kRangeGroups`) for the
  twelve range groups binds, styles, shows and handles the Month buttons, instead of twelve
  copies of each handler; it also draws the header and the messages.
- The buttons and arrows are EEZ widgets (`ui/aura-lvgl.eez-project`), hidden by default.
- New texts in all 11 languages (10 are machine translations for review): the button, the
  title template, the twelve month names and the three messages. One Chinese glyph was
  added to the 14 px Noto Sans SC subset.

Host tests: `test/test_chart_period` (month numbering, arrow limits, bounds across DST and
year ends, local month of a time, title templates), `test/test_long_chart_series` (slot
counts, exact three-hour merge, gaps, records off the grid, the gas source check, the Month
layout of three-hour line and one-day band slots, every local day of a March and a November
in its own band slot with its local day as span, the step band flat over each day, every
three-hour line point inside its day's step in value and in the filled pixels for a month
of records made from the same readings, the feed handing records only to the builders it
names),
`test/test_long_history` (`hourlyChart` reads the range and the hour in progress once;
`dailyChart` reads the local days and the day in progress; a November with the 25-hour day
read as the chart does, line from the hourly and band from the daily records; refused when
off; `NoCard` without a card), `test/test_chart_band` (cutting at the first and last
column).

Not verified on hardware: the look of the Month button, header and band on the real panels.
