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
