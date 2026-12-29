# Network recovery

What Aura does when Wi-Fi says "connected" but nothing gets through, and the
NTP retry rule that goes with it.

## Why

On Dec 28, 2026 a 7-inch Aura stayed on Wi-Fi ("connected") for a long time
while:

- every NTP sync timed out (`Time: NTP sync timeout after 10000 ms`, about
  every 10 seconds),
- every weather check failed before any HTTP answer (`no_network (HTTP 0)` in
  that firmware),
- its own web page stopped answering.

A restart fixed all three at once. The cause was not found: that firmware
recorded nothing beyond the association. NTP runs on lwIP's raw UDP API and
needs no socket, so running out of sockets alone would not stop it; the whole
IP path was down while the station stayed associated (inferred from the log).

`WiFi.status() == WL_CONNECTED` only says the station is associated with the
router, so nothing in the firmware noticed. Two changes follow.

## NTP retry after a timeout

`TimeManager` started a new sync straight after every timeout once a sync had
ever succeeded: it compared against the last success, which was always more
than `NTP_SYNC_INTERVAL_MS` (6 h) ago. Now a timed-out sync waits
`NTP_RETRY_MS` (5 min) from its start before the next one, the same as before
the first success (`src/core/NtpSchedule.h`, tested in
`test_time_manager_ntp`).

## Internet watchdog

`src/core/InternetWatchdog.{h,cpp}` (rule, host-tested in
`test_internet_watchdog`) and `src/core/InternetHealth.{h,cpp}` (device glue,
called from the main loop):

- **Input:** the device's own internet traffic. It sends nothing itself.
  - NTP: a completed sync is a success, a timeout a failure.
  - Weather (`WeatherApi::pathEvidence`): any HTTP answer is a success; a
    failed name lookup, connection, timeout or dropped connection is a
    failure. Off / not set up / no Wi-Fi count as nothing, and so do a TLS
    failure (the server did answer) and out-of-memory (a reconnect can't fix
    the device's own RAM).
- **Rule:** while the station is connected, 15 minutes of only failures (at
  least 3) asks for one reconnect. Any success, or the link going down or up,
  starts the count over. A dead path is therefore retried once per 15 minutes,
  never in a loop.
- **Action:** `AuraNetworkManager::requestInternetRecovery()`; the network
  owner's next `poll()` takes the same path as a detected link loss (stop mDNS,
  state off, `startSta()` a second later, which disconnects and associates
  again). It is skipped during an OTA upload.
- **Log** (the reason for next time), for example:

  ```
  W Net  no internet 900s (6 failed NTP/weather); reconnect #1; int RAM 41200/26624; sock 6/16; RSSI -58; IP 192.168.1.40 gw 192.168.1.1
  W WiFi reconnecting: link is up but the internet is unreachable
  ```

  `sock` counts lwIP's open sockets (`src/core/SocketCensus.h`, also added to
  the weather failure reason in [WEATHER.md](WEATHER.md)); `reconnect #` counts
  reconnects since the last success.

With NTP and weather both off the watchdog has no evidence and never acts.

## Not done

- No device restart if reconnecting doesn't help. A restart did fix the Dec 28
  state; whether a Wi-Fi reconnect alone does is not known yet.
- No probe of its own (ping, DNS, HTTP).

## Sources checked

ESP-IDF has no built-in connectivity watchdog: its watchdogs (task, interrupt,
RTC) only catch stuck code (ESP-IDF Programming Guide, "Watchdogs"). Write-ups
of the "connected but no data" state on ESP32 recommend the same ladder used
here: watch real application traffic, reconnect the station first, restart
only as the last step.

## Joining the network

When Aura cannot join its Wi-Fi network it tries 3 quick times, then retries
in the background every 30 seconds for as long as it takes. Every retry
restarts the station from scratch (`WiFi.mode(WIFI_OFF)`, then a full
all-channel scan with no saved BSSID or channel), so nothing from a failed
attempt is carried into the next one. The background retry only runs while
Wi-Fi is off; `InternetWatchdog` only acts while connected, so the two never
overlap.

The System Log screen lists warnings and errors only. Until Dec 29, 2026 a
failed join showed up there as two lines every 30 seconds that never said why:

```
W WiFi  STA disconnected (reason=36 STA_LEAVING, rssi=-128 dBm, ...)
W WiFi  connect transient failed early, enter error state; background retry in 30 seconds
```

The driver's real reasons were logged at Info (hidden), and reason 36 was
Aura's own `WiFi.disconnect()` ending the attempt. `core/WifiJoinLog.{h,cpp}`
now decides the wording:

- Every disconnect reason the driver reports during an attempt is counted, and
  the failure line names them with plain words, most frequent first:
  `connect transient failed early: 2x NO_AP_FOUND (network not seen); 4 failed tries over 1 min, retry in 30 s; RAM int 41k free/18k largest, psram 6.1M`.
- A "leaving" disconnect (8 ASSOC_LEAVE, 36 STA_LEAVING) within 5 s after Aura
  itself disconnected is logged at Info as `STA stopped by Aura (...)`. The
  same reason without a recent request (a router can send it) stays a warning.
- The first 3 background failures are warnings; after that each failure goes
  to Info and one summary warning appears every 10 minutes:
  `still can't join Wi-Fi: 26 failed tries over 12 min (24x NO_AP_FOUND, 2x AUTH_EXPIRE); retrying every 30 s; RAM int 41k free/18k largest (45k at 1st fail), psram 6.1M`.
- When it finally joins after failures that reached the screen, a warning
  closes the story: `connected after 31 failed tries over 15 min, IP: ...; RAM ...`.

### Memory in every join line

Every one of those lines ends with the memory at that moment (Dec 29, 2026:
the owner suspected memory, since the Dec 28 jams were blamed on internal RAM
and the network had not changed):

- `int 41k free/18k largest`: internal RAM free and the largest single piece.
- `(45k at 1st fail)`: internal free when this run of failures began (from the
  second failure on). If it keeps falling from one summary to the next while
  nothing else changes, something is leaking across retries and only a
  restart gives it back.
- `psram 6.1M`: PSRAM free.

A line is one System Log entry (191 characters). The counts and the memory
always fit; the reasons list drops its plain-word hints, then gets cut, to
make room (`WifiJoinLog::compose*`).

Why internal RAM can matter here even though the join starts: Arduino's
`wifiLowLevelInit` (WiFiGeneric.cpp) replaces the sdkconfig buffer settings
with dynamic buffers (4 static RX, dynamic TX) unless
`WiFi.useStaticBuffers(true)` is called, which Aura does not. In ESP-IDF 6.1's
`libpp.a`, `esf_buf_alloc_dynamic` takes several buffer types from the OS
adapter's `_malloc_internal` (internal, DMA-capable RAM) every time one is
needed, and returns no buffer when that fails (read from the disassembly; which
frame types those are is not documented). A frame dropped that way would show
up as a timeout such as NO_AP_FOUND or AUTH_EXPIRE, not as an error. This is
a possibility, not something seen on a device: the memory in these lines is
there to confirm or rule it out.

### Driver calls that fail

Arduino's WiFi library prints a failed `esp_wifi_init`, `esp_wifi_start`,
`esp_wifi_connect` or `esp_wifi_scan_start` only to the serial port and gives
Aura a bare `false`. The IDF build wraps those four (`-Wl,--wrap`,
`main/CMakeLists.txt`); `src/modules/WifiDriverCalls.cpp` returns the real
result unchanged and logs, for example,
`esp_wifi_connect failed: ESP_ERR_NO_MEM; RAM int 12k free/3k largest, psram 6.1M`.
It is a warning the first time a call fails with a given error and again at
most every 10 minutes while it keeps failing the same way
(`WifiJoinLog::DriverErrorGate`); repeats in between go to Info.

### Leaks across retries

One retry cycle was traced (Dec 29, 2026) through Aura and Arduino 3.x:
`WiFi.mode(WIFI_OFF)` stops Wi-Fi, unregisters Arduino's event handlers,
destroys both esp-netifs and calls `esp_wifi_deinit`; `WiFi.mode(WIFI_STA)`
re-creates them. Each registration has a matching removal
(`esp_event_handler_instance_register` / legacy `esp_event_handler_unregister`,
which matches by handler; `Network.onSysEvent` / `removeEvent`), the web
server starts once (`EspHttpServerBackend::begin` returns if running), mDNS is
stopped before and started only after a join, and `WifiJoinLog` keeps fixed
arrays. No leak was found in that source. The closed Wi-Fi libraries cannot be
read that way, which is what `at 1st fail` is for.

The retry timing is unchanged. Tests: `test/test_wifi_join_log`.
