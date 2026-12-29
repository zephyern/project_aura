# Device chart features

Status: being built as a stack of small pull requests. Every feature here is optional and
ships **off**; nothing changes on the device until its setting is turned on. This file
grows with each pull request in the stack.

The sensor charts on the device's info screen draw the five-minute history
([FIVE_MINUTE_HISTORY.md](FIVE_MINUTE_HISTORY.md)). The longer ranges added later in this
stack read the long-term SD history ([LONG_HISTORY.md](LONG_HISTORY.md)).

## Chart or text on the sensor pages

Each sensor page shows either its text (thresholds and explanation) or its chart, picked
with the chart/text button in its top bar. The last pick applies to every sensor page and
is saved in the config file (`ui` section, key `info_chart_view`, default `false` =
text), so it survives a restart. A page with no chart (AH, MR, DP and AQI unless
`derived_enabled` is on, and pressure before its altitude is set) shows its text and leaves
the saved pick as it was. This is how the
device behaves, not an optional feature, so it has no switch. The rules are in
`src/ui/InfoChartView.{h,cpp}`; host tests in `test/test_info_chart_view`.

## Derived readings (`derived_enabled`)

Dew point (DP), absolute humidity (AH), mold risk (MR) and the air quality index (AQI) are
worked out from other readings; the device shows them on their own sensor pages. With
`derived_enabled` on, those four pages get a chart like the other sensors: the chart/text
button, the 1h/3h/24h ranges and, when turned on, Month, Year and Lifetime. The switch is
off by default (Settings › MORE › DP AH MR AQI CHARTS on the device, or System › Device
Charts on the web page). **Off**, the four pages are the text pages they always were: no
chart/text button, no chart, nothing moved.

- **Same numbers as the page.** Each point uses the formula the page itself shows:
  `MathUtils::compute_dew_point_c`, `compute_absolute_humidity_gm3` and
  `compute_mold_risk_index` on the temperature and humidity, and
  `AirQualityEngine::evaluate` on the particle, CO2, VOC, NOx, HCHO and CO readings.
  The shared calculation is `DerivedMetrics::fromEntry` (`src/core/DerivedMetrics.{h,cpp}`);
  the web charts call the same function.
- **1h, 3h and 24h are worked out when the chart is drawn**, one point per five-minute
  entry of ChartsHistory, from that entry's averages. Nothing new is stored in
  ChartsHistory: its entries, files and RAM are unchanged. An entry missing an input (its
  valid bit clear) or with inputs the formula refuses is a gap in the line, never zero.
  A derived point has no min/max band (it comes from averages). AQI is evaluated with
  `gas_warmup` false: ChartsHistory never records VOC or NOx during the gas warm-up
  (ChartsHistory.cpp), so an entry holds only readings the page would have used.
- **Month, Year and Lifetime** read the four readings' own columns in the SD history log
  ([LONG_HISTORY.md](LONG_HISTORY.md), "Quarter-hour row format"), so the log must be on,
  as for every other sensor.
- **Where the chart sits.** DP, AH and MR use the relative-humidity chart panel and its
  range buttons; the panel moves into the page shown, and that page's four band lines give
  way to the chart, as on the RH page. AQI uses the formaldehyde panel, on its own page
  (the page shown when no HCHO sensor is fitted). The range picked is shared with RH, and
  for AQI with HCHO.
- **Colours** come from the author's thresholds: the dew point and absolute humidity bands
  of DisplayThresholds (dew point in the unit the device shows), mold risk 0-2 green, 3-4
  yellow, 5-7 orange, 8-10 red (the page's dot), AQI green up to 50, yellow up to 75, red
  above (AirQualityEngine bands as the page colours them). The rules are in
  `src/ui/DerivedChart.{h,cpp}`.
- **Not on the multi-sensor chart**: the four stay out of its picker.

### The humidity row

The RH chart panel (RH, AH, MR and DP pages) shares its range-button row with the page's
pair of page buttons: AH | RH on the RH and AH pages, MR | DP on the MR and DP pages (which
otherwise stack them down the right side). The generated places put that pair at x 608-780,
where All (629-725) and the full-screen arrow (737-780) also go, so with long-term history
or the arrow on the buttons covered each other. With the chart on, the row is laid out by
`RangeRow::place` (`src/ui/RangeRow.{h,cpp}`) and applied by `RangeRowView`
(`src/ui/RangeRowView.{h,cpp}`, from `UiController::sync_humidity_range_row`):

- The arrow's room at the right end when the full-screen switch is on, then the pair, then
  the range buttons from the left, 12 px between the groups.
- The pair keeps its generated size (74 px, 24 apart) when the range buttons still fit at
  their generated places: history off, with or without the arrow, nothing but the pair
  moves (and only with the arrow, to its left). With history on, the pair narrows to 60 px,
  10 apart, and the six range buttons share the rest evenly, 8 px apart: 96 px wide
  without the arrow, 87 px with it.
- A range label wider than its button's inside (2 px clear of each border) is drawn in the
  14 px font of the language. Today that is only Finnish "Kuukausi" in the 87 px case.
- With the chart off, and on the text pages, every button is back at its generated place.
  In full screen the row keeps the places it had (its buttons are hidden). A rebuilt
  sensor screen reads the generated places again.

The sizes and gaps are our picks. The render check (`tools/tests/lvgl9_ui`, screens 41 to
43, and `check_humidity_rows`) lays out all four pages with history off and on and the arrow
off and on in all 11 languages, and fails if any two of the range buttons, the pair and the
arrow overlap, any of them leaves the chart's width or reaches the chart, or a range label
leaves its button; it also checks that the generated places do collide. Host tests:
`test/test_range_row`. Not verified on hardware.

Host tests: `test/test_derived_metrics` (formulas against published values, gaps, AQI
against the engine), `test/test_derived_chart` (switch off means no chart, draw-time
points, zones), `test/test_feature_settings`, `test/test_web_charts_settings_api_utils`.

### Derived readings on the web dashboard

The Charts tab follows the same `derived_enabled` setting. **Off**, the page and every
answer of `/api/charts` and `/api/charts/long` are what they were before: there is no
Derived button, `group=derived` is an unknown group and answers as `core` (as any unknown
group always has), and the four keys are unknown metrics of `/api/charts/long` (400
"Unknown metric"). **On**, a **Derived** button follows PM; it shows four cards (Dew Point,
Absolute Humidity, Mold Risk, AQI). Turning the setting off while Derived is on show
returns the tab to Core.

- **1h, 3h and 24h**: `GET /api/charts?group=derived&window=1h|3h|24h` has the same fields,
  `record_kind` and `timestamps` as the other groups, with the four readings as its
  `series` (`dew_point` in C, `abs_humidity` in g/m3, `mold_risk` and `aqi` in idx). The
  device works each point out when asked, from one five-minute entry, with
  `DerivedMetrics::fromEntry`, the device chart's own calculation; nothing is stored. A
  point without a value is `null` (a gap, never zero). `latest` is the newest entry that
  gives a value. There is no `min`, `max` or other statistics, even with `stats=1`: a
  derived point has no range, so there is no band, as on the device.
- **Month, Year and All**: `GET /api/charts/long?metric=dew_point|abs_humidity|mold_risk|aqi`
  reads the SD history log's derived columns with the device's own reader, and answers as
  for any other metric (`line` and `band`).
- **Zones**: each derived series, and each derived `/api/charts/long` answer, carries
  `"zones": {"bounds": [null, b1, ..., null], "tones": ["green", ...]}`, the coloured zones
  the device draws (`DerivedChart::zones`, the dew point in C): one more bound than tones,
  the open outer ends `null`. The page draws them behind the line in its own status
  colours (green good, yellow moderate, orange poor, red hazard) at a faint strength, cut
  to the chart; they never widen its scale. A derived answer without zones is shown as a
  red message on its card, never drawn without them.
- **Units and scale**: the dew point follows the page's temperature unit, zones included.
  With the value scale on, the four use the device's axis rules (dew point like
  temperature; absolute humidity from 0; mold risk 0 to 10; AQI 0 to 100).
- **Not in Compare**: the derived cards have no Compare button and the four stay out of the
  picker, as out of the device's multi-sensor chart.
- **Errors**: with the setting on, `group=derived` answers 503 `THRESHOLDS_UNAVAILABLE`
  when the display thresholds are not available, and the long route answers 503 "Display
  thresholds unavailable for the derived charts"; the page shows the message in red where
  the charts go.

Tests: `scripts/tests/dashboard-chart-derived.test.mjs` and the host tests
`test/test_web_derived_charts` (switch off: every `/api/charts` answer equals the one
captured from the code before this change, byte for byte; switch on: each point equals
`DerivedMetrics::fromEntry` on the same entry, gaps stay `null`, zones as the device's) and
`test/test_web_long_charts_api_utils` (the four keys only with the setting on; zones on a
Month answer).

Not verified on hardware: the look of the Derived cards on a real browser against a real
device.

## Full-screen chart (`fullscreen_enabled`)

With `fullscreen_enabled` on, a sensor page showing its chart has an arrow button at the
right end of the range-button row (1h ... All), level with those buttons, its right edge
on the chart's right edge. A tap grows the chart to everything under the top bar and hides every other button; the
arrow turns into a collapse arrow in the top bar, and a tap on it puts the page back. The switch is off by
default (Settings › MORE › FULL SCREEN on the device, or System › Device Charts on the web
page). **Off**, no arrow is created and the pages are drawn exactly as before.

- **What full screen shows.** Only the chart, the top bar and the collapse arrow. The top
  bar keeps the sensor's status dot, value and unit, and its title says what the chart
  shows: the sensor, the range and, on Month and Year, the period, e.g.
  `CO2 | Month | Nov 30 – Dec 29` or `CO2 | 24h` (see "Top bar title" below). Every other
  button on the page is hidden: the range buttons (1h ... Lifetime), back, the chart/text
  button, the period arrows and pressure's altitude button, and the chart's panel covers
  the thresholds and explanation text under it.
  Holding the chart still opens the multi-sensor chart (`multi_enabled`).
- **The arrow moves into the top bar** (our pick), at the right end where the back
  button was and as tall as it, so it covers no data and the chart can start right under
  the top bar.
- **Re-fit.** The panel moves into a page-sized box under the top bar. With the range
  buttons hidden the chart starts `ChartFullScreen::kFullChartTop` (12 px) below the top
  bar and keeps its width and the room for the time labels under it
  (`ChartFullScreen::fullLayout`): 369 px high on the 800x480 screen, against 174 px on
  the normal page. The chart is then redrawn at once, so the value labels, MAX/MIN/NOW
  tags, band, time labels and overlays are placed from its new size, the same way they
  are on the normal page.
- **Back to normal.** Another tap on the arrow, leaving the sensor page (including the
  hold that opens the multi-sensor chart), changing sensor, switching the page to text,
  opening pressure's altitude panel or turning the switch off all put the chart back. Every
  hidden button gets back the visibility it had when full screen started
  (`ChartFullScreen::HiddenButtons`); the ones with their own rules (Month/Year/Lifetime
  switches, chart/text, altitude, period arrows) are then set by those rules.
- The rules are in `src/ui/ChartFullScreen.{h,cpp}` (host tests in
  `test/test_chart_full_screen`), the arrow and the move in
  `src/ui/ChartFullScreenView.{h,cpp}`, which the render check
  (`tools/tests/lvgl9_ui`, screens 23 to 27) draws with the device's own code.

### Top bar title

The title in a sensor page's top bar is placed so it never scrolls
(`src/ui/ChartHeaderTitle.{h,cpp}` for the text and the choice of form, host tests in
`test/test_chart_header_title`; `src/ui/ChartHeaderView.{h,cpp}` for measuring and placing,
which the render check draws).

- **Where it goes.** The room runs from the right edge of the sensor's dot, value and unit
  (and pressure's altitude button when it shows) to the left edge of the chart/text button
  (or the back button), 8 px clear of each (`ChartHeaderView::room`). On Month and Year the
  ‹ › arrows sit at the two ends of that room and the period title is centred between them;
  the arrows keep their place whether or not they show, so the title does not move as you
  step. In full screen the room ends at the collapse arrow.
- **What it says.** Normal page, Month and Year: the period, `Nov 30 – Dec 29` (the range's
  name before the clock is set). Full screen, every range: `sensor | range`, plus
  `| period` on Month and Year. The parts are split by `|` because the UI fonts have no
  middle dot. The short ranges are named as their buttons are (`1h`, `3h`, `24h`, the
  same in every language).
- **Fitting.** The title is measured in three forms and drawn in the first that fits the
  room (`ChartHeaderTitle::choose`): the top bar's 18 px font on one line, the 14 px font on
  one line, then the 14 px font on two lines (`Nov 30 –` over `Dec 29`, or
  `CO2 | Month` over the period). If none fits, the two-line form is cut off with "..." and
  the System Log says so; the render check fails if any language's longest Month or Year
  title needs that, on the CO2 page, on the pressure page (its altitude button leaves the
  least room) and in full screen.

### Full screen on the web dashboard

The web dashboard's Charts tab follows the same switch. **Off**, no arrow is drawn and the
tab is exactly as before.

**On**, each chart card has an arrow button at the right end of its header, after the
latest values (one per card, since the tab shows several charts at once; our pick). A
click grows that chart to the height of the window and, as on the device, hides every
other button: the range buttons, the group buttons (Core, Gases, PM), Compare and the
period arrows (the Month or Year title stays). The other cards are hidden too, the card
stays full width, and the chart keeps 48 px under it for its time labels (our pick). The chart is then drawn
again at its new height, so the value scale, MAX/MIN/NOW tags, band and outdoor line are
placed from its new size. The arrow turns into a collapse arrow.

- **Back to normal:** the collapse arrow, Escape (our pick), leaving the Charts tab or
  turning the switch off. The range then shown is kept.
- A new window size draws the full chart again at the new height. A window too short for
  more than the normal 140 px keeps the normal height.

Page tests: `scripts/tests/dashboard-chart-full.test.mjs` (5 cases).

## Settings

All chart settings live in one `charts` section of the stored config. The single list of
keys is `ChartsSettings::kFields` in `src/config/ChartsSettings.h`; the config loader, the
saver and the web API all walk that list, so a new setting is one new row there.

| Key | Default | What it turns on |
| --- | --- | --- |
| `band_enabled` | `false` | Faded min/max band on the 1h/3h/24h charts |
| `multi_enabled` | `false` | Multi-sensor chart, opened by holding a sensor chart |
| `axis_enabled` | `false` | Value scale and pinned MAX/MIN/NOW tags on the single-sensor charts ("Value axis" below) |
| `fullscreen_enabled` | `false` | Full-screen arrow on the sensor charts ("Full-screen chart" below) |
| `derived_enabled` | `false` | Charts on the dew point, absolute humidity, mold risk and AQI pages ("Derived readings" below) |

- A key missing from the stored config keeps its default (off), like every other setting.
- `StorageManager::saveChartsSettings` saves the whole section; when the save fails it puts
  the previous values back, logs `failed to persist chart settings` and returns false.
- The Month, Year and Lifetime ranges are not in this section. They are drawn from the
  history log ([LONG_HISTORY.md](LONG_HISTORY.md)), so they follow its one setting,
  `history.log_enabled` (long-term history): on, the log writes and all three buttons show;
  off, neither. Turning it on needs a ready SD card. Older test builds saved
  `month_enabled`, `year_enabled` and `lifetime_enabled` here; those keys are no longer read,
  and the next save of this section leaves them out.
- A saved change applies at the next chart refresh (within about five seconds); no restart.

### Web API

`GET /api/charts/settings` returns `{"success":true, <every key>}`.

`POST /api/charts/settings` takes a JSON object with **every** key and nothing else, each
`true` or `false`. Anything else is refused with HTTP 400 and an error that names the
problem and lists the accepted keys, for example
`Unknown field: bands (fields: band_enabled)` or `Missing field: band_enabled (fields: ...)`.
During a firmware update it answers 503. A failed save answers 500. On success it returns
the saved values in the same shape as the GET. Both the GET and the POST also carry
`history`: the history settings (the GET of `/api/history/settings`), so the Charts tab
knows whether the Month, Year and All buttons show. On a failed save the page keeps the
switches as they were set and shows the reason in red under them.

The dashboard's System tab has a **Device Charts** group with one checkbox per setting and
a **Save chart settings** button. The band, the value scale, the full-screen arrow and
the derived charts also have switches on the device (Settings › MORE ›, [SETTINGS_MORE.md](SETTINGS_MORE.md));
both save through `FeatureSettings`, so they change the same stored setting. The
multi-sensor chart switch is on the web page only.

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
  never cut off. The MIN/NOW/MAX labels still show the line's values. (Month, Year and All
  do the opposite: their scale fits the line alone; see "Scale of the long charts".)
- A chart with two lines (the temperature chart with weather on, `docs/WEATHER.md`) draws one
  band per line, each in its own line's colour; the Y axis fits both lines and both bands.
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
bad input, a band past the scale cut at the edges with its slope kept), `test/test_chart_plot`
(scaling, conversion, filters, scale widening and the line-only scale, entries without a range), `test/test_charts_history` (`metricValid`, `metricHasRange`).

Not verified on hardware: how readable the band is on the real panels (4.3" and 7"); the
opacity may need tuning after a look on a device.

### On the web dashboard

The dashboard's Charts tab follows the same `band_enabled` setting. It reads the saved
settings once (`GET /api/charts/settings`, the same read as the System tab) and again after
every save there. With the band on it asks `GET /api/charts` with `stats=1`, which already
returns each interval's `min` and `max` (null for a legacy snapshot or a gap), and every line
gets a band in its own colour at 40 % opacity under it. The rules are the device's: the band
breaks wherever the line breaks and at every interval without a range, and the scale grows
to fit the band (`bandScale: 'widens'`; Month, Year and All pass `'line'`, below); the min/max under each chart still show the line's values. With the band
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

## Month range (long-term history, `history.log_enabled`)

With long-term history on, every range group on the info screen (all twelve sensor charts) gets a
fourth button, **Month**, after 24h. Month shows the last 30 days, a rolling window of whole
local days ending today (see "Rolling windows" below):

- **Line:** one point per three hours, the sample-weighted mean of the three hourly
  summaries in that slot (`HistoryAggregates::combine`, the same merge the history files
  use, so it is the exact mean of every reading, not a mean of means).
- **Band:** one flat step per local day, from the lowest to the highest reading of that
  day, taken from the daily records. Each step covers its whole day, midnight to midnight,
  so every three-hour line point of a day lies inside that day's band. The band is part of the Month view and is drawn whatever
  `band_enabled` says (that setting is about the five-minute charts).
- **Data:** the line reads the hourly files (`/aura/history/hourly/YYYY-MM.csv`, UTC hours)
  through `LongHistory::hourlyChart`, which reads every hour that starts inside the window
  with `HourlySummary::readRange` (it already crosses the UTC month files). The band
  reads the daily files (`/aura/history/days/YYYY.csv`, local years) through
  `LongHistory::dailyChart`, every day that starts inside the window. Both share one
  reader (`LongHistory::chartRead`: the long-term history lock, the same answers, records
  limited to the range, then the hour or day still in progress). No copy of the file logic.
- **Header:** the sensor name is replaced by the window's first and last day ("Nov 29 –
  Dec 28", from the language's day template `LabelChartDayTitle` and short month names)
  between ‹ and › buttons. Each arrow moves one whole window (30 days). ‹ stops at the
  window holding the oldest record's day (`LongHistory::firstDayKey`), › stops at the
  window ending today: there is no future window. An arrow that cannot move is hidden, so
  with less than 30 days of history there are no arrows. A title too long for the space
  scrolls.
- **Time labels:** the day of the month on every fifth day counting back from the window's
  last day (six labels over 30 days, the rightmost one today), each at the middle of its
  own local day (`ChartPeriod::monthWindowTicks`), so every number names the day under it.
  Every fifth day is our pick: six numbers fit the seven label slots every chart has.
- **Messages instead of an empty chart:** "Long-term history is off", "No SD card – history
  off" (the log is on but no card is ready; the alert bar's own text, `MsgStorageNoCard`, so
  both say the same), "History could not be read" (after the read error is logged) and
  "Clock not set" (no trusted time, so no today for a window to end on). While a web operation holds the history for a moment, the chart keeps what
  it had and retries at the next refresh.
- **Reading cost:** the window is read once and kept; it is read again only when the sensor,
  the window (a step, or the date changing, which moves every window on a day) or (for the
  window ending today) the hour changes, never on the five-second refresh.
  The optional gas chart shows only records of the gas sensor fitted now.
- Turning the setting off while Month is on screen returns that chart to 3h.

### Scale of the long charts

Month, Year and All fit the Y scale to the **line alone**; the band does not widen it
(`ChartPlot::BandScale::LineOnly`). Daniel, Dec 29, 2026: "for monthly we should focus on
the line, not the bars". A long chart's band is each day's (or week's) lowest and highest
reading, so one short spike (a VOC index jumping to 480 for a few minutes while the 3-hour
averages stay between 43 and 158) used to stretch the scale to 0–800 and squash the line
into the bottom fifth of the plot. Now the scale fits 43–158 (0–200 with the value scale on)
and the band is cut at the plot's top and bottom rows.

- **Cutting:** `ChartBand::forEachRect` interpolates the band's edges towards their real
  values and cuts each pixel column at the plot, so a band peak past the top keeps its
  slope instead of bending at the edge; a column wholly beyond an edge draws nothing.
- **Unchanged:** the 1h/3h/24h charts' band still widens their scale (`BandScale::Widens`),
  and the MIN/NOW/MAX tags show the line's values as before.
- **Why the top was 800:** the value scale (`axis_enabled`) always has four divisions on a
  round step of 1, 2 or 5 times a power of ten, starting at a multiple of the step at or
  below the lowest value (`MultiChartAxis::fit`). For a band reaching about 480: a step of
  100 gives at most 0–400, too short, so the step became 200 and the top 4 × 200 = 800. Not
  a bug in the fit; it was the band, now out of the scale, that asked for it. A line of
  43–158 gets a step of 50: 0–200.
- **Web dashboard:** the same rule: `buildChartSvg` takes `bandScale` (`'widens'` for
  1h/3h/24h, `'line'` for Month, Year and All; a band without one is refused with an error),
  and the bands are drawn inside a clip of the plot.

Host tests: `test/test_chart_plot` (a line-only band leaves the scale to the line, also with
no line), `test/test_chart_band` (the cut), `test/test_long_chart_series` (the Month step
band leaves the scale alone), `scripts/tests/dashboard-chart-band.test.mjs` (the web rule and
the clip) and `dashboard-chart-month.test.mjs` (Month, Year and All pass `'line'`).

### Rolling windows

Month and Year are rolling windows of whole local days ending today
(`ChartPeriod::rollingWindow`), from local midnight on the first day to local midnight after
the last, so the window ending today runs to tonight's midnight and its last hours are
still empty. Whole days keep the daily band and the daily reads ("every day that starts
inside the window") lined up with the window: no partial day at either edge.

- A window is a single integer, the period: 0 ends today, -1 is the window before it, and
  so on. ‹ › add or take one, so the arrows are plain integer limits (`ChartPeriod::Navigator`)
  and a window follows today as the date changes.
- **Month** window p holds the 30 days ending 30 × −p days before today: on Dec 28, 2026,
  window 0 is Nov 29 – Dec 28 and −1 is Oct 30 – Nov 28.
- **Year** window p ends on today's date −p years earlier and starts the day after the end
  of the window before it: on Dec 28, 2026, window 0 is Dec 29, 2025 – Dec 28, 2026 and −1
  is Dec 29, 2024 – Dec 28, 2025. That is 365 days, or 366 when it holds a 29th of February.
  On a 29th of February the earlier windows end on the 28th. Stepping by the calendar date
  was chosen over a fixed 365 days because a fixed count drifts a day against the date
  every leap year (after four steps back the title no longer ends on today's date), while
  windows that end on the same date each year never overlap or leave a gap and their title
  always names today's month and day.
- The oldest window is the one holding the first record's day (`ChartPeriod::oldestPeriod`),
  so it usually starts before the first record and its earlier days are empty.
- The dates are local calendar dates, so a window crossing a daylight saving change is an
  hour shorter or longer than its days × 24 hours (`mktime` decides the midnights).

Both Month grids are anchored at local midnight on the window's first day. Each record goes to the slot that holds its middle (`LongChartSeries::Builder`).
The band has one 24-hour slot per day (`LongChartSeries::kMonthBandSlotSeconds`): a local
day is 23 to 25 hours, but an hour of daylight saving shift cannot move a day's middle out
of its slot, so every day keeps its own step (a fall-back month's extra hour leaves one
empty slot at the end). The line has three-hour slots
(`LongChartSeries::kMonthLineSlotSeconds`) of hourly records; in a zone with a half-hour
offset the first and last line slot of a window may each miss one hour.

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
window whose last three-hour slot is partial (one holding the fall back, 721 hours) the
line's last point sits after midnight at the window's end and the band stops a pixel or two
short of the right edge.

How it is built:

- `src/ui/ChartPeriod.{h,cpp}`: the rolling windows and their numbering, the ‹ › limits
  (`Navigator`), the oldest window, the time labels and the title templates (each token
  exactly once).
- `src/ui/LongChartSeries.{h,cpp}`: puts history records on a regular grid of slots and
  hands the slots to `ChartPlot` as samples, so the line, band, unit conversion and axis
  code are the ones the short charts use. It names the Month slot sizes, and its `Feed`
  hands the records of one chart read to the line, the band or both.
- `src/ui/LongChartLoad.{h,cpp}`: the one load of each long range, shared by the screen and
  the web route: the period's reads, the slot layout, the arrow limits and the outcome (ready,
  history off, no card, busy, unreadable), logging a read error once. The screen calls it
  from the main loop, which never waits for the history lock; the web route calls it from
  the web server's task, which waits up to five seconds, like the other web reads of the
  history (`LongHistory::ChartCaller`).
- `src/ui/UiControllerLongCharts.cpp`: one table (`UiController::kRangeGroups`) for the
  twelve range groups binds, styles, shows and handles the Month buttons, instead of twelve
  copies of each handler; it also draws the header and the messages.
- The buttons and arrows are EEZ widgets (`ui/aura-lvgl.eez-project`), hidden by default.
- New texts in all 11 languages (10 are machine translations for review): the button, the
  title templates (`LabelChartPeriodTitle` "{month} {year}" for Year, `LabelChartDayTitle`
  "{month} {day}" for Month, e.g. German "{day}. {month}", Japanese "{month}{day}日"), the
  twelve month names and the three messages. One Chinese glyph was added to the 14 px Noto
  Sans SC subset. The titles use the short month names and join the two days with " – "
  (U+2013, in every UI font: `tools/check_ui_font_coverage.py`).

Host tests: `test/test_chart_period` (arrow limits; the Month and Year windows, contiguous,
at any time of day; windows crossing the spring and fall daylight saving changes; the 29th
of February; the oldest window, including one starting before the first record and a first
day after today; the Month and Year labels, also across daylight saving; the title templates
in English, German and Japanese), `test/test_long_chart_series` (slot
counts, exact three-hour merge, gaps, records off the grid, the gas source check, the Month
layout of three-hour line and one-day band slots, every local day of windows holding March 8
and November 1 in its own band slot with its local day as span, the step band flat over each day, every
three-hour line point inside its day's step in value and in the filled pixels for a month
of records made from the same readings, the feed handing records only to the builders it
names),
`test/test_long_history` (`hourlyChart` reads the range and the hour in progress once;
`dailyChart` reads the local days and the day in progress; the 30 days ending Nov 30 with the
25-hour day read as the chart does, line from the hourly and band from the daily records; the
arrow limits; a window crossing the fall back that starts two weeks before the first record,
its earlier days empty and Nov 1 in band slot 15; refused when off; `NoCard` without a card), `test/test_chart_band` (cutting at the first and last
column).

### On the web dashboard

The Charts tab follows the same long-term history setting: while it is on, a **Month** button
follows 24h; with it off the page is what it was before. Month shows the same window the
device would, from the same reads (`LongChartLoad`, above), through one new route:

`GET /api/charts/long?range=month&metric=<key>&period=<0|-1|-2|…|latest>`

- `metric` is a chart key of `/api/charts` (`co2`, `temperature`, `optional_gas`, `pm25`, …).
- `period` is a window (0 ends today on the device's clock, −1 is the 30 days before it;
  "Rolling windows" above) or `latest` (0).
- Answer: `period`, `first_day` and `last_day` (the window's days as day keys, `YYYYMMDD`,
  in the device's local time), `oldest` and `latest` (the ‹ › limits), `unit`, and
  `line` (`start`, `slot_seconds`, `mean`, `min`, `max`: the three-hour points) and `band`
  (`start`, `slot_seconds`, `min`, `max`, `span_start`, `span_end`: one step per day with its
  local day). Times are Unix seconds; a slot without records is `null`; values are in the
  units of `/api/charts` (the optional gas in ppb when its sensor reports ppb).
- When the window cannot be read the answer is `success: false` with a `status` and the
  device's own message: `off` (503, long-term history is off or did not start) and
  `no_card` (503), `unreadable` (500), `clock_not_set` (503), `busy` (503, "Long-term
  history is busy; the chart loads on the next refresh") and `no_period` (400, "No such
  30-day window in the long-term history", a window outside the limits). The page shows the message in red where the charts go.

The page reads one window per line of the group, draws the line at the middle of each
three-hour slot and the band as one flat step per local day, always (as on the device),
cut at the first and last point. The header shows the window's days from the answer's
`first_day` and `last_day` ("Nov 29 – Dec 28"; the button's name until the first answer)
between ‹ and ›, hidden where the device hides them. It keeps each window's answers and reads
them again when the hour changes, past windows too (every window moves when the device's date
changes), never on the five-second refresh. While the history is busy it keeps the window on
show and tries again on the next refresh. Turning the setting off while
Month is on show returns the tab to 3h. The page is English only, like the rest of the
dashboard, so the month names and messages are the English ones.

Tests: `scripts/tests/dashboard-chart-month.test.mjs` and the host tests
`test/test_web_long_charts_api_utils` (request checks, every failure answer, the window's
JSON with its days, gaps and the ppb scale) and `test/test_long_history` (the screen's and
the web's load give the same window; the arrow limits; off and no card).

Not verified on hardware: the look of the Month button, header and band on the real panels.

## Year range (long-term history, `history.log_enabled`)

With long-term history on, every range group gets a **Year** button after Month. Year shows the last 12 months, a rolling window of whole local days ending today ("Rolling windows" above):

- **Line and band:** one point per local day: the day's mean, and a band from its lowest to
  its highest reading. Both come from the daily files (`/aura/history/days/YYYY.csv`, local
  years) through `LongHistory::dailyChart`, which shares one reader with `hourlyChart`
  (`LongHistory::chartRead`: the same lock, the same `Off`/`NoCard`/`Busy`/`Failed` answers,
  records limited to the range, then the day still in progress). One read feeds both grids.
- **Header:** the months of the window's first and last day ("Dec 2025 – Dec 2026", from
  `LabelChartPeriodTitle` and the short month names) between ‹ and ›, each moving one whole
  window (12 months); ‹ stops at the window holding the oldest record's day, › at the window
  ending today.
- **Time labels:** the short month name of every second month from January (Jan, Mar, May,
  Jul, Sep, Nov) whose middle lies inside the window, each centred on the middle of its own
  month, in the language's body font (the Chinese and Japanese names are characters): six
  or seven over a window (for the window ending Jun 15, 2026: Jul, Sep, Nov, Jan, Mar,
  May). Evenly spaced ticks were used first and could not work: a year does not split into
  equal steps that land in alternate months, so seven ticks over 2026 read Jan, Mar, May,
  Jul, Sep, Oct, Dec. The labels come from `ChartPeriod::yearWindowTicks` and sit at each
  month's middle on the time scale. Two months per label is our pick, January-aligned so
  the same months are named as the window moves.
- The messages, the hourly re-read of the window ending today, the gas sensor check and the
  return to 3h when the setting is turned off work as for Month.

The grid has one 24-hour slot per day from local midnight on the window's first day. A local day is
23 to 25 hours long, but a daily record goes to the slot holding its middle, and an hour of
daylight saving shift cannot move a middle out of its slot, so every day keeps its own point.

How it is built: the Month code became two tables of long ranges, so Year is one new row
in each and not a second copy: `LongChartLoad` (slot sizes, reader, an optional band reader
and the rolling window: what the screen and the web share) and
`UiController::kLongRangeSpecs` (setting, button text, title, time labels and whether the
band is drawn in steps). Month names `hourlyChart` as its reader and
`dailyChart` as its band reader and draws its band in day steps; Year has no band reader,
so its one `dailyChart` read feeds the line and the band, and its band joins one point per
day like its line (both have one point per day, so the line stays inside it). `UiLocalization`
now names the body fonts of each language in one place (`bodyFont14`/`bodyFont18`).
New texts: the button and twelve short month names in all 11 languages (10 machine
translations for review).

Host tests: `test/test_long_chart_series` (every day of a 12-month window with both daylight
saving changes gets its own slot); the windows themselves are tested in `test/test_chart_period`; `dailyChart` itself is tested with Month in
`test/test_long_history`.

### Year on the web dashboard

The Charts tab follows long-term history the same way: while it is on, a **Year** button
follows Month; with it off the page is what it was before.
The route is the Month one with `range=year` and `period` a window (0, −1, …) or `latest`;
the answer has the same fields (`first_day` and `last_day` of the 12-month window), a line
and band of one slot per day, and `no_period` ("No such 12-month window in the long-term
history") for its own failures. The page draws one point per day with the band joined like
the line, as on the device, the window's months between ‹ and › ("Dec 2025 – Dec 2026"),
and day names like "Mar 5" in the tooltip. Keeping, re-reading and the
messages work as for Month.

Tests: `scripts/tests/dashboard-chart-month.test.mjs` (the Year button and its order, a
window's points and band, the header), `test/test_web_long_charts_api_utils` (the Year
request and JSON with the window's days) and `test/test_long_history` (a year read for both callers).

Not verified on hardware: the look of the Year button and month labels on the real panels.

## Lifetime range (long-term history, `history.log_enabled`)

With long-term history on, every range group gets an **All** button after Year. It shows
everything recorded, from the oldest record to now, from the week ladder
(`/aura/history/weeks/w1.csv`, `w2.csv`, ... `w1024.csv`, UTC weeks from Monday
2026-01-05).

- **Level:** `LifetimeChart::chooseLevels` takes the finest ladder level whose buckets
  from the oldest record to now number at most 300 (`WeeklySummary::kMaxPointsPerLevel`,
  the same bound the ladder keeps per level) for the line, and the next finer level for
  the band (one week when the line is weekly). A year of data is about 52 weekly points;
  after 300 weeks the line becomes two-weekly with a weekly band, and so on.
- **Reading:** only the band level is read, through `LongHistory::weeklyChart`. Two band
  records combine exactly into one line slot (`LongChartSeries::Builder`), so the coarser
  file is not needed. The ladder writes only complete buckets, so `weeklyChart` follows the
  level's file with the one-week records after its last bucket and then the week in
  progress: the chart always reaches the present.
- **Header:** there is no period to step, so the sensor name stays and there are no ‹ ›.
- **Time labels:** like Year, each label names one calendar period and sits at that
  period's middle, so no period is skipped or named twice (`ChartPeriod::spanTicks`). The
  period is the shortest step that keeps to the seven labels: every 1, 2, 7 or 14 days
  (`12-04`), every 1, 2, 3, 4 or 6 months counted from January (`2026-11`), or every 1, 2, 5,
  10, 20, 50 or 100 years (`2026`). A period is labelled when its middle is on the chart.
  The step list and the `MM-DD` day form are our picks.
- Records before the ladder's anchor (2026-01-05) are not in the ladder; the chart starts
  at the anchor. The messages, the hourly re-read, the gas sensor check and the return to
  3h when the setting is turned off work as for Month.

How it is built: `src/ui/LifetimeChart.{h,cpp}` (the level choice), one more row in
`LongChartLoad` (its layout from `LifetimeChart`, its week-ladder reader, and a navigator with a
single period and the oldest record's start) and in `UiController::kLongRangeSpecs` (no title),
`LongHistory::weeklyChart` (the same reader as the hourly
and daily charts) and `LongHistory::firstRecordStart`. The button text is in all 11
languages (10 machine translations for review).

Host tests: `test/test_lifetime_chart` (one week, the 300-point limit, doubling levels and
their alignment, the anchor, impossible times), `test/test_long_history` (`weeklyChart` at
level 1 and at a level with no file yet, an unknown level, `firstRecordStart`, the Lifetime
load for both callers; refused
when off; `NoCard` without a card).

Not verified on hardware: the look of the All button and the year-month labels.

### Lifetime on the web dashboard

The Charts tab follows long-term history the same way: while it is on, an **All** button
(the device's text) follows Year; with it off the page is what it was before. The route is
the Month one with `range=lifetime` and `period=latest` (or `0`, its one period); the answer
has the same fields without `year` and `month`, the line on the ladder level
`LifetimeChart` chose for it and the band on the finer level, and `no_period` ("The Lifetime chart has one
period: 0 or latest") for its own failures. As on the device there is no ‹ › header; the band
joins one point per band slot, and the line runs straight between its own slot middles over
it, so it shows the device's line; dates read like "Mar 5, 2026". It is read again each hour,
like the device's.

Tests: `scripts/tests/dashboard-chart-month.test.mjs` (the All button, no header, the line
between its middles over the band), `test/test_web_long_charts_api_utils` (the request, the
JSON without year or month, the off message) and `test/test_long_history` (the Lifetime load).

## Multi-sensor selection model

The rules for choosing what the multi-sensor chart shows, as a pure class with no
screen yet (the screen is the next change): `MultiChartSelection::Selection` in
`src/ui/MultiChartSelection.{h,cpp}`.

- **Grouped by unit.** The series and their units come from the dashboard's chart table
  (`WebChartsUtils`, now walkable with `chartMetricCount` / `chartMetricAt`), so the device
  and the dashboard never disagree. The optional gas takes the unit of the fitted sensor
  (`DfrOptionalGasSensor::unitForType`: ppm, ppb for ozone, %Vol for oxygen) instead of the
  table's fixed ppm, so ozone groups with HCHO (ppb). Groups are listed in the order their
  unit first appears.
- **Two units at most**, one per Y axis. Adding a series of a third unit is refused with
  `Toggle::ThirdUnit` and changes nothing, so the screen can say so plainly. A unit keeps its
  axis while any of its series is selected, so the other unit never jumps sides.
- **Hide and show keep the data.** A hidden series stays selected and keeps its unit's axis;
  only removing it frees the axis.
- **Outdoor temperature.** While weather is on (`sensorSeries(..., outdoor = true)`), the
  outdoor temperature is one more series, last, with the unit `C`, so it groups with the
  indoor temperature and shares its axis. `kMaxSeries` already counts it.

Host tests: `test/test_multi_chart_selection` (7 cases), `test/test_web_charts_utils` (+1).

## Multi-sensor chart (`multi_enabled`)

With `multi_enabled` on, **holding** (long press) any sensor chart on the info screen opens a
full-screen chart that draws several sensors together over the last 1h, 3h or 24h, or over
Month, Year or All from the SD long-term history (below). The
chart that was held is added to the lines already chosen (or shown again if it was hidden).
With the setting off a long press does nothing, exactly as before; turning it off while the
screen is open returns to the sensor's own chart.

- **Tap hint.** With the setting on, a short tap on a sensor chart shows a small
  "Hold chart to compare" tag near the top middle of the chart (`MsgChartHoldToCompare`,
  all 11 languages, 10 machine translations). It hides by itself 3 s after the last tap
  (`ChartHoldHint::kShowMs`; 3 s is our pick), as soon as the setting is turned off, when a
  hold opens the multi-sensor chart, and when the screen is left. With the setting off a tap
  shows nothing. The tap is LVGL's `SHORT_CLICKED`, which is not sent after a long press
  (plain `CLICKED` is), so a hold never also shows the hint (`src/ui/ChartGestures.h`).
  It takes the free spot nearest the top middle that is clear of the lines, the MAX, MIN
  and NOW tags and their dots, and the legend (`ChartAxisView::placeClear`); tags pinned
  while it shows keep clear of it in turn, so the two never touch. With no free spot it is
  not shown and the reason is logged.

- **Screen.** `page_multi_chart` (EEZ, last screen id): the title, 1h / 3h / 24h /
  Month / Year / All, **LINES** and **BACK** in the header (the buttons are sized so the
  widest text of every language fits: Finnish "Kuukausi" and "TAKAISIN", Polish "Całość",
  French "COURBES"; the render check measures them); the chart with one Y axis on each side, the unit above each
  axis, times below, and a legend of the chosen lines in colour.
- **Two Y axes.** Each unit gets its own axis (LVGL charts have exactly two: primary and
  secondary Y, which is why two units is the limit). `MultiChartAxis::fit` picks the
  smallest round axis (steps of 1, 2 or 5 times a power of ten) holding every visible line
  of that unit; both axes have four divisions so they share the grid lines, and each gets
  its own point scale and decimals so small values (e.g. 0.012 ppm) keep their detail.
- **LINES** opens the list of every sensor, grouped under its unit, with the unit beside each
  name. Tapping a row adds or removes that line. Picking a third unit is refused and the
  screen says so ("Only two units fit, one per side. Remove the lines of one unit first.");
  nothing is swapped silently.
- **Hide a line** by tapping its legend chip; it fades and its line goes, but it stays chosen
  and its unit keeps its axis, so tapping again brings it straight back.
- **Values** are read exactly as each sensor's own chart reads them
  (`UiController::read_recent_samples`, shared with the single charts) and shown in the
  same display units (°C/°F, hPa/inHg, MSL pressure when an altitude is set). No band here.
- **Outdoor temperature** ("OUTDOOR", the temperature chart's legend name and colour) is
  in the list while weather is on, under the temperature's unit, so it shares the indoor
  temperature's axis in °C or °F. 1h/3h/24h read its five-minute history like the
  temperature chart's outdoor line; Month/Year/All read its long-term history columns
  (`outdoor_temp`, only records whose `outdoor_temp_source` is the weather API).
- The chosen lines are kept in memory until restart. A different optional gas sensor (which
  can change its unit group), or weather turned on or off (which adds or removes the
  outdoor line), starts the selection again.
- Each sensor has a fixed colour (`src/ui/MultiChartPalette.h`), so a line keeps its colour
  whatever else is shown. Any two lines can be on the chart together, so every pair of colours
  is at least 20 apart in CIEDE2000, lines often shown together (one unit: the PM lines; CO2,
  CO and the optional gas; VOC and NOx; and temperature with outdoor, CO2 and humidity) at
  least 32, and none is darker than L* 55 on the dark chart;
  `test/test_multi_chart_palette` fails otherwise and names the pair. For scale: the first CO2
  blue (`#4FC3F7`) was 12.8 from the outdoor cyan, and the two 3 px lines looked the same.
  Outdoor keeps the cyan of the temperature chart's outdoor line (`#00E5FF`), so it is the
  same line on both; CO2, the line most often beside it, is no longer blue. The others were
  picked by a search that kept each as close to its old colour as the distances allowed. These are
  the multi chart's own colours; each sensor's own chart keeps its theme colour.

#### Month, Year and All on the multi-sensor chart

- **Same ranges as the sensor charts.** Month (the last 30 days, three-hour points), Year
  (the last 12 months, one point a day) and All (the week ladder from the first record) use
  the sensor charts' reads, grids, windows and calendar labels (`LongChartLoad`); the three
  buttons show only with the long-term history on, and turning it off while one is on show
  goes back to 3h.
- **‹ ›** in a row between the two unit labels step a whole window; the window's days are
  between them ("Nov 30 – Dec 29"), placed by the sensor page's title code
  (`ChartHeaderView`), or the range's name before the clock is set. All has no row. The
  window is the same one the sensor charts show (`period_navs_`), so stepping here moves
  theirs too; choosing Month or Year opens on the window holding today, as on a sensor page.
- **One read for every line.** `LongChartLoad::loadLines` feeds one line builder per selected
  series from a single pass over the range's files, so three lines cost one read, not three.
  Hidden lines are read too, so tapping a chip never reads the card. The window holding now
  is read again once an hour, as on the sensor charts.
- **Memory.** The builders' slots and the finished lines are in PSRAM
  (`PsramAlloc::Vector`, a standard allocator over `PsramAlloc::alloc`), never internal RAM:
  a Year line is 365 samples of 16 bytes, three lines about 17.5 KB. Only one set is held,
  freed before the next read, when the range goes back to 1h/3h/24h and when the screen
  closes. Each read logs the internal RAM before and after
  (`InternalRam::logChange("MultiChart", "Month", ...)`), as the sensor charts' long reads do.
- **Lines only.** The multi chart draws no band, so each axis fits its lines alone.
- **Messages** in the middle of the chart, as on the sensor charts: clock not set, history
  off, no card, unreadable. Busy (the web holds the history for a moment) keeps what was
  drawn for that window, or draws nothing until the next refresh.

Host tests: `test/test_multi_chart_axis` (5 cases), `test/test_chart_hold_hint` (8 cases:
a tap shows the hint, it hides after 3 s, a new tap restarts the time, millis() wrap-around,
never with the setting off, switching off or holding hides it). The LVGL check
`tools/tests/lvgl9_ui/chart_gesture_check.cpp` presses a real LVGL chart: a tap reaches only
the tap handler, a hold only the hold handler. `test/test_long_history` reads Month and Year
lines for temperature, CO2 and the outdoor temperature in one pass, and the render check
(`tools/tests/lvgl9_ui`, screens 44 to 48) checks the header in all 11 languages, every
period title in the row, and draws Month, Year and All with three lines, Month with the most
lines two units allow (PM1, PM2.5, PM4, PM10, CO2, CO, optional gas; screen 47), and every
line colour at once as a colour check (screen 48; the chart itself never shows more than two
units). Its look on the
4.3" and 7" panels has not been checked on a device.

### Multi-sensor chart on the web dashboard

The web dashboard's Charts tab follows the same `multi_enabled` setting. With it off the tab
is exactly as before: no button, no request, nothing drawn differently.

With it on:

- Each chart card gets a small **Compare** button next to its title (the web has no long
  press, so the button stands in for the device's hold). It adds that chart's lines to the
  ones already chosen, or shows a hidden one again, and opens one card in place of the chart
  grid: the title, 1h / 3h / 24h (then Month, Year and All while long-term history is on),
  **Lines** and **Back**, the chart with one Y axis on each side, the unit above each axis,
  the first and last time below, and a legend of chips.
- **Axes** are fitted the same way as on the device (`multiAxisFit` is `MultiChartAxis::fit`
  in JavaScript: four divisions, steps of 1, 2 or 5 times a power of ten, decimals from the
  step), so both sides share the grid lines.
- **Lines** lists every sensor the page charts, grouped under its unit; a row adds or removes
  that line. A third unit is refused with the device's message ("Only two units fit, one per
  side. Remove the lines of one unit first."), shown in red; nothing is swapped. A Compare
  that would add a third unit opens the chart on the two units already there with the list
  open and that message, as on the device.
- **Legend chips** hide a line without dropping it; its unit keeps its axis.
- **Values** come from the same `/api/charts` reply the cards use (one request per group the
  chosen lines come from, the same display units). No band here, as on the device.
- **Month, Year and All** follow the sensor charts' rules: the buttons exist only while
  `history.log_enabled` is on, and turning it off while one is on show goes back to 3h.
  Month is the last 30 days and Year the last 12 months, rolling; All is the lifetime week
  ladder. Each chosen line reads its own `/api/charts/long?range=…&metric=…&period=…` answer
  (one request per line, the sensor charts' `readLongChart`), kept for the hour like theirs:
  read again when the range, the window or the hour changes, or for a newly added line.
  Lines only: each row is a slot middle and each line's value there is `lineValueAt`, so the
  band and the slots' min and max are never read and the axes fit the lines alone.
  A period row between the two unit labels (as on the device) shows the window's days
  ("Nov 29 – Dec 28", "Dec 2025 – Dec 2026"; the button's name until the device sends them)
  with ‹ › stepping a whole window between the oldest one and the one ending today; All has
  no period row. A new range starts on its current window. The multi chart's window is its
  own: reading it leaves the sensor charts' window and arrows as they were.
  When the window cannot be read, the device's message (history off, no SD card, clock not
  set, unreadable) shows in red in place of the plot, with the buttons still there; busy keeps
  what is on show and reads again on the next refresh, as the sensor charts do.
- **Outdoor temperature.** While weather is on, the Lines list has **Outdoor** right after the
  indoor temperature, with the temperature chart's outdoor colour (`#00e5ff`) and the
  dashboard's temperature unit (°C/°F), so it shares the indoor temperature's axis. It reads
  the `outdoor_temp` series of the core group for 1h/3h/24h and `metric=outdoor_temp` for
  Month, Year and All. Compare on the temperature card still adds the indoor line only.
  Weather turned off removes it from the chosen lines (freeing its axis if it was the last
  line of its unit).
- Line colours are the device's multi chart colours (`MULTI_LINE_COLORS`, the same values
  as `src/ui/MultiChartPalette.h`), not the web cards' own: the cards repeat colours
  (pressure and PM4 are both `#0ea5e9`), and any two lines here must be told apart.
  `scripts/tests/dashboard-chart-multi.test.mjs` checks the two lists match.
- The choice is kept until the page reloads; a different optional gas unit starts it again.
  Back, the page's own range or group buttons, and turning the setting off return to the
  chart cards.

Page tests: `scripts/tests/dashboard-chart-multi.test.mjs` (14 cases: the axis against the
device's test values, adding lines, the third unit refused, hide and show again, a new gas
unit, the setting turned off, one read per group and one line per visible sensor, the lines
list, no button with the setting off, the long range buttons only with history on and the
fall back to 3h, a Month window read once per line with axes fitted to the lines only and
the hourly re-read, ‹ › stepping and All with no period row, the device messages and busy,
the outdoor line in the list, on the temperature axis and read for Month).

## Value axis (`axis_enabled`)

With `axis_enabled` on, every single-sensor chart (1h, 3h, 24h, Month, Year and Lifetime,
and the two-line temperature chart with weather on) has value labels up its left side and
its MAX, MIN and NOW tags pinned to the points they describe. The switch is off by default
(Settings › MORE › SCALE + TAGS on the device, or System › Device Charts on the web page).

**Off** is the stock chart, unchanged: no value labels, the chart at its full width, the
stock scale (`src/ui/ChartStockAxis.cpp`, the stock code moved into one file: a padded
range around the values with a step rounded per sensor, the temperature chart's span
floor and divisions, humidity's 0 to 100 % clamp, pressure's own padding), the MIN, NOW and
MAX tags in their corners with the stock 70 % see-through background, the two-line
temperature chart's MIN/NOW/MAX chips showing both values side by side, and the hold hint
at the top middle. `test/test_chart_stock_axis` checks the moved stock scale against
values from upstream's code. The chart is redrawn at the next refresh when the switch
changes.

Everything below describes the switch **on**.

- **Labels.** Five round values, one on each horizontal grid line from the bottom to the
  top, each with the sensor's unit (`22°C`, `800ppm`, `45%`), in the 14 px font and the
  time labels' muted colour (`src/ui/ChartValueAxis.cpp`, `src/ui/ChartAxisView.cpp`).
  The range comes from `MultiChartAxis::fit`, the multi-sensor chart's fitter, so both
  charts pick their round steps (1, 2 or 5 times a power of ten) the same way. Before
  fitting, each chart keeps its old smallest span (e.g. 80 for VOC), humidity stays within
  0 to 100 %, and the charts whose axis never went below 0 before (PM, HCHO, CO and the
  optional gas) still start at 0 or above.
- **Room.** The plot gives up 40 px on its left for the labels (our pick); a wider label
  (`1200ppm`) widens that so no label is cut. The chart's right edge stays put. The day
  band and the chart message are moved with the chart.
- **Our picks:** five labels, the 40 px margin. Plain LVGL labels were used
  rather than LVGL's `lv_scale` widget so the labels match the multi-sensor chart's.
- **Tags never cover a line.** MAX sits above the highest drawn point with an 8 px gap,
  MIN below the lowest, and NOW up and to the left of the last point (else down-left, then
  the other sides), each with an 8 px dot on its point in the line's colour
  (`src/ui/ChartTags.cpp`). Every spot is checked against every segment of every line on
  the chart, kept 3 px away, as well as against the other tags, the dots, the legend and
  the hold hint. The tags never change the value axis: it is fitted to the values alone,
  so the line fills as much of the chart as it can. Instead a tag may sit past the top or
  bottom grid line, in the chart's padding inside its border. A tag that would leave that
  area slides back inside it; when every spot next to its point is taken it goes to the
  nearest free spot. With no free spot at all the tags and dots are hidden
  and the reason is logged, rather than drawn over the line. The first of equal highs or
  lows wins. Gaps in the line are skipped. A chart with no values keeps the tags in their
  corners (showing `--`) with no dots.
- **Solid tags.** Tags, the legend chips and the hold hint have a solid background, so no
  line shows through. Its colour is what the earlier 70 % see-through tag showed over the
  chart (`UiController::solid_tag_bg`), so the look is unchanged where nothing is behind.
- **Two-line temperature chart.** The labels describe the indoor line's unit, which both
  lines share. Indoor MAX/MIN/NOW tags show indoor values only and pin to the indoor
  line; the outdoor line gets its own MAX/MIN/NOW tags in its cyan, pinned to its own
  points (our pick; it replaces the earlier tags that showed both values side by side).
- **Spacing constants** (ours): 8 px between a point and its tag, 3 px between a tag and a
  line, 4 px between tags. NOW to the up-left first and the solid colour are ours.
- **Each chart's own edges.** Before the labels move a chart's left edge, its edges as the
  layout made them are remembered so switching the scale off can put them back
  (`src/ui/ChartFrameTable.h`, 16 slots). A chart's entry is forgotten when the chart is
  deleted (`LV_EVENT_DELETE`). Until Dec 29, 2026 entries were never forgotten: the sensor
  screen's 12 charts are deleted when you leave it and built new on the next visit, so
  the second visit filled the table, every later chart logged
  `ChartAxis: no room to remember chart 17's edges` and that chart's scale, colour zones and
  tags were skipped on every refresh, and a new chart at a freed address could pick up an old chart's edges.

### Value scale on the web dashboard

The web dashboard's Charts tab follows the same `axis_enabled` setting. With it off the tab is
exactly as before: the padded scale, no labels, and the min/max row under each chart.

With it on, every chart card (1h, 3h, 24h, Month, Year and Lifetime, and the two-line
temperature chart with weather on):

- **Scale.** Fitted to the readings alone with the device's rule (`valueAxisFit` is
  `ChartValueAxis::fit` in JavaScript, with each chart's limits from the device: stored steps
  per unit, the 0 floor for concentrations, humidity's 100 % ceiling), so a chart shows the
  same round range on both. Readings that cannot be fitted show that in red instead of a
  chart.
- **Labels.** Five values up the left side, one per grid line, each with the unit, in the
  indoor line's unit on the two-line chart.
- **Tags.** MAX, MIN and NOW sit next to the points they describe, each with a dot on its
  point in the line's colour, placed by the device's rule (`placeChartTags` is
  `ChartTags::place` in JavaScript: the same candidate spots, 8 px gap, 3 px clear of every
  line, 4 px between tags), after the card is drawn so each tag's real size is used. The
  20 px above and below the plot is room for them (our pick). With no free spot at all the
  tags and dots are hidden and the reason is logged. On the two-line chart each line has its
  own three tags in its colour.
- **The min/max row** under the chart is left out, since MIN and MAX are on the chart (our
  pick); the latest values stay in the card's header.
- Lines are checked as straight segments between the drawn points; the web draws them
  smoothed, which can bend a little past a segment between two points.

Page tests: `scripts/tests/dashboard-chart-axis.test.mjs` (9 cases: the switch, the fit
against the device's test values, the limits and labels, tag spots against the device's
values, no overlaps over 40 crowded scenes, a line pushing a tag away, extremes with gaps,
the card with the switch off and on, the fitted scale in the drawing).

Host tests: `test/test_chart_value_axis` (23 cases: round steps for a temperature day, a CO2
range, spans widened to the minimum, the 0 floor and the 100 % ceiling, bad input, label
text, the margin, gaps skipped, tags next to their points, tags sliding inside at the edges,
tags at the top and bottom moved off their dots, MAX at NOW, the legend kept clear, six tags
never overlapping, refusing what cannot fit, the axis fitted to the data alone (19..23 for
the 24h picture's day, 18..26 for the Month's), the same axis with and without tags, MAX
going into the padding above the grid, a line crossing found between points, no tag
touching any line over 120 made-up one- and two-line charts, MAX above and MIN below
whenever the line leaves room, and the hint's spot
clear of tags and lines).
