# Internal RAM

The ESP32-S3 has two kinds of RAM: about 8 MB of PSRAM and a few hundred KB of
internal RAM. Wi-Fi, lwIP (sockets, DNS, every packet), the web server and
every task's stack run on internal RAM. When it runs out, weather checks fail
with `no_memory`, then DNS fails (`dns_failed`), then the web page and NTP stop
answering while Wi-Fi still shows "connected" (Dec 28, 2026, on a 7-inch Aura,
after an SD card went in and the Month/Year/All charts were turned on).

## What goes where

`CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL=4096` (`sdkconfig.defaults.idf61`): a
plain `malloc`/`new` of 4096 bytes or less comes from internal RAM; larger
ones from PSRAM. So the size of a buffer, not what it is for, decided where it
went, and most chart and history buffers are at or just under 4 KB.

Moved to PSRAM explicitly (`core/PsramAlloc.h`, PSRAM first, internal RAM only
when PSRAM is full, as LVGL already does in `core/LvglMemory.cpp`):

| What | Size | Was |
| --- | --- | --- |
| TLS buffers, weather and MQTT (`CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC`) | ~16 KB in + 4 KB out per session, plus the handshake | internal, one ~17 KB piece needed |
| Long-history read buffers (`LongHistoryFiles.cpp`) | 4 KB chunk + 2 KB line, per file read | internal |
| Weather response (`WeatherManager.cpp`) | 4 KB | internal |
| `/api/charts` and `/api/charts/long` JSON (`web/WebJsonPsram.h`) | 1 KB pools, tens of KB for a 24-hour reply, plus the reply text | internal, in 1 KB pieces |

A build whose `sdkconfig.idf61.<profile>` still says
`CONFIG_MBEDTLS_INTERNAL_MEM_ALLOC` stops with an error (`core/InternalRam.cpp`):
an existing sdkconfig keeps its old choice over the defaults file. Delete it
and build again.

Not moved, on purpose:

- Task stacks, the weather task's 10 KB among them. The weather task never
  writes flash, so its stack could go to PSRAM (`xTaskCreateWithCaps`), but
  that is untried on a device; first see what the numbers below show.
- `SPIRAM_MALLOC_ALWAYSINTERNAL` itself. Lowering it moves every small
  allocation in the firmware, including ones that may be used while flash is
  written. Change it only with numbers from a device.

## Seeing the numbers

- Every 15 minutes the log gets one line (`core/InternalRam.h`):
  `Mem internal RAM int free=61234 largest=28672 min=40120 psram free=6123456`.
  When free is under 40 KB or the largest piece under 20 KB it is a warning,
  `internal RAM low: ...`, so it shows on the device's System Log.
- The SD mount and each Month/Year/All load on the device log
  `mount: int free a->b largest c->d` (tag `SD`) and
  `Month: int free a->b largest c->d` (tag `Charts`) at Info, on the web
  page's log. A load that doesn't give its memory back shows as a lower
  "free" on the next one.
- A weather failure's reason already names free/largest internal RAM and
  open sockets; the System Log card now wraps lines so the whole reason shows
  (`ui/DiagLogText.h`).

## Leak check

`test_long_history_files` reads one file 50 times and checks that the heap
in use is the same before and after (`test_repeated_reads_free_everything_they_take`).

## Network watchdog

`no_memory` does not count toward the Wi-Fi reconnect (`WeatherApi::pathEvidence`):
a reconnect frees no RAM, and needs some. The DNS failures and NTP timeouts that
follow do count, so a device stuck this way still gets its reconnect.
