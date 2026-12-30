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
- **Check now** (web page, System → Outdoor Weather, under the status line)
  runs a check at once instead of waiting for the next five-minute mark, then
  shows its result under the form: the temperature, or the failure and its
  reason in words (see "When a check fails"). It works only while the saved
  settings are on and set up. Presses before the check starts share it; a
  press while a check is running gets one more check right after it. The
  regular checks then carry on at the five-minute marks. The page waits up to
  30 seconds for the result (the device's request timeout is 10 seconds).
  There is no Check now on the device itself.
- Settings saved while a check is running get their own check right after it
  (that check's result is for the old settings and is dropped).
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

| What happened | Status (`status`) | Web page | Device card |
|---|---|---|---|
| Wi-Fi not connected (no request is made) | `no_wifi` | No Wi-Fi connection | No internet |
| The server name did not resolve | `dns_failed` | Weather server name not found (DNS) | Weather service error |
| No TCP connection (or no free socket) | `connect_failed` | Can't connect to the weather server | Weather service error |
| The connection or TLS handshake took too long | `timeout` | Weather server timed out | Weather service error |
| TLS handshake or certificate check failed | `tls_failed` | Secure connection (TLS) failed | Weather service error |
| The device ran out of memory for the request | `no_memory` | Out of memory for the request | Weather service error |
| Connected, then the connection broke before a full answer | `connection_lost` | Connection to the weather server dropped | Weather service error |
| HTTP 401 | `key_rejected` | Bad API key | Bad API key |
| Any other HTTP error (including 429) | `service_error` | Weather service error | Weather service error |
| Answer is not JSON, is cut off, or lacks `main.temp` / `dt` | `bad_json` / `missing_field` | Weather service error | Weather service error |
| Turned on without a key or a place | `not_set_up` | Not set up | Set up on web page |

A request that got no HTTP answer keeps its own reason in words (`detail` in
`GET /api/weather/settings`, shown after the status on the web page, and in the
log line `weather check failed: <status> (clock set|not set; <detail>)`): the
step that failed (`connect`, `headers` or `body`), the ESP-IDF error name,
esp-tls's last error with the mbedTLS code and certificate-verify flags, the
socket errno, and the free and largest-free-block internal RAM at that moment
(`int RAM <free>/<largest>`; TLS buffers come from internal RAM,
`CONFIG_MBEDTLS_INTERNAL_MEM_ALLOC`), and how many of lwIP's sockets were open
(`sock <open>/<max>`; with all taken, no new connection can open). For example:

```
weather check failed: no_memory (clock set; connect ESP_ERR_HTTP_CONNECT; tls ESP_ERR_MBEDTLS_SSL_HANDSHAKE_FAILED -0x008D flags 0x0; errno 0; int RAM 38120/22528; sock 5/16)
```

`-0x008D` is mbedTLS 4's out-of-memory code (`PSA_ERROR_INSUFFICIENT_MEMORY`),
which is reported as `no_memory`. The clock state is in the line because the
certificate's dates are not checked (`CONFIG_MBEDTLS_HAVE_TIME_DATE` is off),
so an unset clock does not fail TLS; the line shows it so that is never guessed.
The device card has room for one short translated line, so every failure with
Wi-Fi up shows **Weather service error** there; the web page and the log carry
the exact reason. A place lookup that fails the same way answers 502 with the
web text and the detail in brackets.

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
  failed. A failure never blinks: the dot is about the data, not an alert.
  At night it dims like every sensor dot (`UiOutdoorTemp::dotLook`): green
  goes grey, yellow goes faint and only red stays bright. The card looks again
  every second, so the dot ages, a new check shows without waiting for a
  sensor change, and the dot follows night mode as it turns on or off.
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
  in its line's colour (a line with no data shows `--`). With the value scale
  on (`charts.axis_enabled`, [CHARTS_HISTORY.md](CHARTS_HISTORY.md), "Value
  axis") the value labels on the left are in the indoor unit, which both lines
  share, and each line instead has its own MAX/MIN/NOW tags in its line's
  colour, pinned to its own points. The comfort zones describe the indoor line
  only.
- Outdoor temperature is not in the multi-sensor chart yet.
- The on/off switch is on the web page and on the device (Settings › MORE ›,
  [SETTINGS_MORE.md](SETTINGS_MORE.md)); both change the same stored setting.
  The API key and the location are set on the web page only.

### On the web dashboard

The web page's charts follow the same rule (Daniel, Dec 25 2026, "Yes, add it
to the web"): while weather is on (the device's status is not off), the
**Temperature** chart on the Charts tab draws an **Indoor** line in its usual
colour and an **Outdoor** line in cyan (`#00e5ff`), on every range, each with
its own band when the band is on. The latest values and the min/max under the
chart show both lines, indoor first, each in its line's colour; both are in
the chosen temperature unit. The Compare button leaves the outdoor line out,
like the device's multi-sensor chart. With weather off the charts are exactly
the original ones.

- `GET /api/charts?group=core` adds an `outdoor_temp` series (unit `C`) right
  after `temperature` while weather is on; other groups never carry it, and
  the shape version stays 3.
- `GET /api/charts/long?metric=outdoor_temp` reads the month, year and
  lifetime lines from the long-term history with the device's own reads and
  its weather-API source rule (`ChartsHistory::chartSourceFor`); with weather
  off the key is refused like any unknown metric.
- The page reads the weather state once (`/api/weather/settings`) before its
  first chart and again whenever the weather settings are saved or reloaded;
  if that read fails the charts show the error in red instead of a chart.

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
- Scope: device screen, charts and history, and the web page's charts (Daniel,
  Dec 25 2026, replacing the Nov 9 device-only scope; see "On the web
  dashboard" above). The chart export (`/api/charts?format=history`) still
  skips it so its `aura.history.v3` layout stays the same, and MQTT and the
  DAC outputs are unchanged.

## Web API

| Route | Body | Notes |
|---|---|---|
| `GET /api/weather/settings` | — | `enabled`, `key_saved`, `location_set`, `place_label`/`lat`/`lon` when set, `status`, `status_text`, `detail` when the last check failed with a reason in words, `seq` (changes with every new result and every settings save), `temp_c`/`dt` when the last check worked. Never the key. |
| `POST /api/weather/settings` | `{"enabled": bool, "api_key"?: str, "location"?: {"lat", "lon", "label"}}` | `enabled` is required. Unknown fields are refused by name. One save: if it fails, nothing changes. |
| `POST /api/weather/check` | `{}` | Check now: makes a check due at once and answers 202 with the same fields as `GET /api/weather/settings`. The result arrives when `seq` changes. 409 while weather is off or not set up; unknown fields are refused by name. |
| `POST /api/weather/geocode` | `{"kind": "city" \| "zip", "query": str, "country": str}` | All fields required. Needs a saved key (409 otherwise). Returns up to five `matches`. |

All POST routes answer 503 while a firmware update is running.
