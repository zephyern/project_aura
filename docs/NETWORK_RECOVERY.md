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
