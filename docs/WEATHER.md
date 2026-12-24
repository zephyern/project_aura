# Outdoor weather (optional)

Off by default. When it is off, the Aura makes no weather requests and nothing
on the device or the web page changes except the "Outdoor Weather" settings
group itself.

## Setting it up

1. Get a free API key from [OpenWeatherMap](https://openweathermap.org/api).
   The Aura needs its own key; the free plan allows 60 calls a minute and
   1,000,000 a month, and the Aura makes one call every five minutes.
2. Open the Aura's web page, **System → Outdoor Weather**.
3. Paste the key. It is stored on the device and never sent back to the page
   or written to the log; the page only says "API key saved". To change it,
   type a new one; leaving the box empty keeps the saved key.
4. Pick **City name** (for example `Denver,CO`) or **ZIP / postal code**,
   type the 2-letter country code (required; there is no default country) and
   press **Find place**. Save the key first: the lookup uses it.
5. Pick the right match from the list, tick **Outdoor temperature from
   OpenWeatherMap** and press **Save weather settings**.

The lookup uses OpenWeatherMap geocoding (`geo/1.0/direct` with `limit=5`, or
`geo/1.0/zip`). Only the chosen match's latitude, longitude and label are saved.

## How it runs

- A check runs right after the settings are saved or the device starts, then on
  every five-minute mark of the clock (`:00`, `:05`, ...). Until the clock is
  set from the network it runs every five minutes from the last check.
- Each check is one HTTPS request to `data/2.5/weather` with `units=metric`, on
  its own task so the screen never waits for the network. The certificate is
  checked against the firmware's certificate bundle.
- Readings are kept in °C.
- Every successful reading logs the measurement time OpenWeatherMap reports
  (`dt`). That shows how often the free plan really refreshes, so the poll
  interval can be checked against it.

## When a check fails

There is no grace period: a failed check shows its reason at once and the old
value is dropped.

| What happened | Shown as |
|---|---|
| Wi-Fi not connected, or no answer (DNS, TLS, timeout) | No internet |
| HTTP 401 | Bad API key |
| Any other HTTP error (including 429) | Weather service error |
| Answer is not JSON, is cut off, or lacks `main.temp` / `dt` | Weather service error |
| Turned on without a key or a place | Set up on web page |

## On the screen

Only the indoor temperature card changes; every other card stays where the
owner put it. With the setting off the card is exactly the original one.

- With the setting on, the temperature card is split like the humidity card:
  **INDOOR** on top, **OUTDOOR** below, a divider line between them. Each half
  has its caption, value, unit and status dot. Outdoor air has no comfort
  range, so the outdoor dot says how good the reading is
  (`UiOutdoorTemp::dot`): grey before the first check, green for a good check
  whose measurement time (`dt`) is at most 30 minutes old, yellow when it is
  older or its age cannot be told (clock not set), red when the latest check
  failed. The card looks again every second, so the dot ages and a new check
  shows without waiting for a sensor change.
- The outdoor half shows the temperature in the indoor temperature unit,
  `---` before the first check, or the reason a check failed (table above),
  never an old value.
- Tapping the card opens one temperature chart with two lines: indoor in the
  usual chart colour (tan) and outdoor in cyan (`kOutdoorTempLineColour`,
  `0x00E5FF`), with an INDOOR and an OUTDOOR chip in the bottom right corner,
  each in its line's colour. Both lines are drawn on every range (1h/3h/24h, and month, year and
  lifetime when those are on) and share the range choice. When the chart band
  is on, each line gets its own faded low/high band in its line's colour. The
  MIN/NOW/MAX badges show both values, indoor first and outdoor second, each
  in its line's colour (a line with no data shows `--`). The comfort zones
  describe the indoor line only.
- Outdoor temperature is not in the multi-sensor chart yet.
- The switch is on the web page only for now.

## History

Each successful reading is also recorded as the outdoor temperature metric
(`METRIC_OUTDOOR_TEMP`, the 15th chart metric) with its source, so a physical
thermometer added later never mixes silently with weather-service readings.

- Source: `ChartsHistory::OutdoorSource` — `1` is the weather API; `2` is kept
  for a thermometer and not written yet. A record has outdoor data exactly when
  it carries a source; anything else is refused when it is loaded.
- Every completed check counts as one new sample; between checks the reading
  is not counted again. A failed check is a gap at once.
- 5-minute history (`/charts.bin` blocks) moved to schema v4. On the first
  start after an update the v3 blocks load with every value kept and no outdoor
  data; each block is rewritten as v4 when its hour comes round again.
- Quarter-hour, hourly and daily files gain the `outdoor_temp_*` columns and an
  `outdoor_temp_source` column holding the word `api` (empty when there is no
  outdoor data). These files are new in this firmware line, so no older layout
  exists to read.
- The daily min/max snapshot moved to version 3 (15 metrics); version 1 and 2
  snapshots and the old single-state file are widened on load, keeping the
  open day and any days waiting to be written.
- The daily CSV gets an `outdoor_temp` row on days with outdoor data, in °C or
  °F like the indoor temperature.
- Scope (Daniel, Nov 9 2026): device screen, charts and history only. The web
  chart export (`/api/charts/history`) skips it, and MQTT and the DAC outputs
  are unchanged.

## Web API

| Route | Body | Notes |
|---|---|---|
| `GET /api/weather/settings` | — | `enabled`, `key_saved`, `location_set`, `place_label`/`lat`/`lon` when set, `status`, `status_text`, `temp_c`/`dt` when the last check worked. Never the key. |
| `POST /api/weather/settings` | `{"enabled": bool, "api_key"?: str, "location"?: {"lat", "lon", "label"}}` | `enabled` is required. Unknown fields are refused by name. One save: if it fails, nothing changes. |
| `POST /api/weather/geocode` | `{"kind": "city" \| "zip", "query": str, "country": str}` | All fields required. Needs a saved key (409 otherwise). Returns up to five `matches`. |

Both POST routes answer 503 while a firmware update is running.
