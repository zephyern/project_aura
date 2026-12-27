# Long-term Aura history (SD card)

Status: being built as a stack of small pull requests. Nothing here changes device
behaviour until the `history.log_enabled` setting is turned on; it ships off. This file
grows with each pull request in the stack.

The existing five-minute history ([FIVE_MINUTE_HISTORY.md](FIVE_MINUTE_HISTORY.md)) keeps
the last 24 hours on flash and is unchanged. Long-term history is a separate, append-only
record on the SD card built from the same completed five-minute intervals.

## Exact aggregates

`src/modules/HistoryAggregate.{h,cpp}` holds, per metric and time bucket, the exact
`double` sum and the sample count instead of a rounded mean, together with the low, the
high and the UTC second at which each was first reached. Every coarser bucket is built by
combining finer ones, so its mean equals the mean computed directly from the raw samples
and no rounding accumulates across levels.

- Combining with an empty aggregate changes nothing.
- When both sides reach the same low (or high), the earlier time is kept.
- Each aggregate carries a metric-specific `source` code. Two non-empty aggregates with
  different sources are never combined; `combine` returns `SourceMismatch` and leaves the
  target unchanged. This is the same rule ChartsHistory applies to optional gas sensors.
- A combined count that would overflow 32 bits returns `CountOverflow`, target unchanged.

Host tests: `test/test_history_aggregate`.

## Source: completed five-minute intervals

ChartsHistory publishes each completed interval to one registered listener
(`ChartsHistory::setIntervalListener`) at the moment it is appended to the ring. The
`CompletedInterval` carries the ring `Entry` plus RAM-only statistics the persisted entry
rounds away: the exact `double` sum per metric and the second (0-299) at which the low
and the high were first reached. The `Entry` layout and the flash schema are those of
[FIVE_MINUTE_HISTORY.md](FIVE_MINUTE_HISTORY.md) (v4 since outdoor temperature).

Only intervals with a trusted UTC start and at least one valid metric are published.
Gaps, intervals started without trusted time, and intervals discarded or refused by the
existing clock checks (backward correction, not later than the newest record) are never
published, so a listener can never receive the same start twice from one session.
One listener is registered at a time: registering a different function or context while
one is set is refused (`false`); registering the same pair again is harmless; unregister
with `nullptr`.

Host tests: `test/test_charts_history` (publication, exact sums and low/high seconds,
gaps, untrusted time, backward clock, single listener).

## Quarter-hour row format

`src/modules/QuarterHourRow.{h,cpp}` encodes and decodes one CSV row per UTC quarter hour
(start a multiple of 900 seconds). The first header column, `start_utc_v2`, also carries
the format version. Then, for each metric in ChartsHistory order with the keys
DailyExtremaHistory already uses (`co2`, `temperature`, ... `optional_gas`), six columns:
`<key>_sum,<key>_count,<key>_min,<key>_min_s,<key>_max,<key>_max_s` (the last metric is
`outdoor_temp`). Then `optional_gas_type` names which optional gas sensor produced
`optional_gas_*` (0 = none), so a reader can show the right unit, and
`outdoor_temp_source` is the word `api` when `outdoor_temp_*` has data and empty when it
has none (any other word, or a mismatch, is refused). Last come the four derived readings,
six columns each in the same form: `dew_point`, `abs_humidity`, `mold_risk`, `aqi`
(metric ids 15-18, `DerivedMetrics` in `src/core/DerivedMetrics.h`). They are not in
ChartsHistory: `QuarterHourLogger` works each one out from every completed five-minute
interval's averages with `DerivedMetrics::fromEntry` (the formula the device page shows)
and adds it as one sample (count 1 per interval), so a quarter's mean, low and high are
over those five-minute values, the same points the 1h/3h/24h charts draw. An interval
missing an input adds nothing. They are written whenever the log is on, whatever
`charts.derived_enabled` says, so the history is there when the charts are turned on.
Summary files (hourly, daily, week ladder) carry the same columns after `end_utc`.

**One format.** `start_utc_v2` is the only format this firmware reads or writes; the log
has never been released, so nothing converts older files. A file whose header names
another version (`start_utc_v1`, written by early test builds without the derived
columns) is refused: never read, appended to, repaired or rewritten, and named on the
alert bar and the web page ("Older-format files" below).

- `_sum` is the exact double sum (`%.17g`); low and high are floats (`%.9g`); both round
  trip bit for bit. `_min_s`/`_max_s` are the seconds into the quarter (0-899) at which the
  low and the high were first reached.
- A metric without samples has `_count` 0 and its other five fields empty.
- Only plain numbers appear, so there is no quoting or escaping, and `.` is always the
  decimal separator.
- Decoding is strict and typed: `UnsupportedVersion` (a `start_utc_vN` other than 2), `BadHeader`,
  `UnknownColumn`, `Malformed` (wrong field count, which is what a row torn by a power cut
  looks like, or a field that is not a plain number), `NonFinite`, `BadValue`. Encoding
  refuses a bad row with a typed result and leaves the output untouched.

Host tests: `test/test_quarter_hour_row`.

## Calendar helpers

`src/core/LocalDate.{h,cpp}` is the one place that turns epochs into dates: thread-safe
`localtimeInto`/`gmtimeInto`, `localDayKey`/`utcDayKey` (YYYYMMDD, only for trusted time
after `Config::TIME_VALID_EPOCH` and years from 2020), `formatDayKey` ("YYYY-MM-DD") and
`formatLocalTime` ("HH:MM:SS"). DailyExtremaHistory and TimeManager used to carry their
own private copies of these; both now call LocalDate, with unchanged behaviour. Long-term
history files are named by `utcDayKey`; charts that group by the viewer's day use
`localDayKey`, which follows the device's time zone through daylight-saving changes
(23- and 25-hour days).

Host tests: `test/test_local_date` (local vs UTC day, both US daylight-saving days,
untrusted time, formatting), plus the existing DailyExtremaHistory and TimeManager tests.

## Directory listing and empty-directory removal

`DailyHistoryStorage` gains `listDir` and `removeEmptyDir`, implemented by SdCardManager with
the POSIX `opendir`/`readdir`/`rmdir` calls the ESP-IDF FAT VFS already provides (it fills
`d_type`; a filesystem that leaves it unknown falls back to `stat`). Results are typed:

- `listDir` → `Listed`, `Absent` (no such directory, not a card fault) or `Failed`
  (`lastFailureKind()` says why). The callback runs under the storage lock and must not
  call back into storage; it returns `false` to stop early.
- `removeEmptyDir` → `Removed`, `Absent`, `NotEmpty` or `Failed`. FatFs reports `rmdir` of a
  non-empty directory as `FR_DENIED`, which the VFS maps to `EACCES`, the same error as a
  read-only card, so SdCardManager first checks for entries and returns `NotEmpty` without
  marking the card unhealthy. The card root is never removed.

Host tests run SdCardManager against a real temporary directory standing in for the card
(`SdCardManager::setTestMountRoot`, host tests only): `test/test_sd_storage_files`. The
DailyExtremaHistory fake storage implements both operations from its in-memory files.

## Files, torn-tail repair and the shared reader

`src/modules/LongHistoryFiles.{h,cpp}`:

- `quarterFilePath` builds `/aura/history/15min/YYYY/MM/YYYY-MM-DD.csv` from a UTC day key.
- `findNewestQuarterFile` walks the year, month and day directories (A5 listing) newest
  first and ignores anything that is not a well-formed day file in the matching directory.
- `repairTail` removes the bytes after the last `\n`, which is what a power cut during an
  append leaves. A file that never completed its header is replaced by the header. The
  file is rewritten only when something is removed, through
  `DailyHistoryStorage::truncateAtomic`, which streams the kept prefix through a temporary
  file and the same atomic replace the other SD writes use, so it never holds the file in
  RAM. Each repair logs one line naming the file and the bytes removed; it is not shown as
  a user error. It runs at boot on the newest file of each kind, before anything appends.
- `readQuarterFile` is the one reader of 15-minute files. It checks the header, then
  delivers every row that decodes; a bad line in the middle (or an unterminated last line)
  is skipped and logged with its line number and reason, and counted in `ReadStats`.
  `DailyHistoryStorage::readRange` reads the file in 4 KiB pieces.

### Older-format files

`LongHistoryFiles::checkHeader` runs before any append, and before `repairTail` when the
15-minute logger or a summary prepares its newest file. A header of another version
(`HeaderCheck::OldFormat`) is refused with nothing written, and so is any other header
that is not ours. The shared reader refuses such a file the same way (`ReadResult::BadHeader`).
Each refusal of an older-format file logs one line naming the file and notes its path
(`noteOldFormat`); the storage verdict then becomes `OldFormat` naming it (below). A
summary file of an older format is never deleted and rebuilt, unlike a damaged one. The
15-minute rows meanwhile wait and are retried as after any write error, so once the
retry queue is full they are counted as lost. The first file noted stays named until
the log is switched off or the device restarts: move it off the card, then restart.

Host tests: `test/test_long_history_files` (real SdCardManager on a temporary directory:
torn row, torn header, untouched clean file, mid-file skip logged, unterminated last line,
foreign header, newest-file search, range read and atomic truncate).

## Forward-only rule

`src/modules/ForwardOnlyGuard.{h,cpp}` is the one rule every long-term history appender
follows: a record is written only if it starts after the file's last record
(`accept(last, new)` → `Accept`, or `ClockBehind` with the last epoch). Equal and earlier
starts are refused, so a clock that moved back pauses recording, with status `ClockBehind`
for the alert bar, until it passes the last record; a clock that moved forward just leaves
a gap. At boot, after the torn-tail repair, `lastQuarterEpoch` reads each file's last good
row. A file whose header is not supported is reported `Failed` and never appended to.
Upstream's own short hold for DailyExtremaHistory keeps working unchanged.

`clearFutureQuarterRows(now)` is the logic behind the "clear future-dated history" action
(its Settings button arrives with the history settings): for a clock once set far ahead,
it cuts today's file at its first row starting after `now`, removes every later day file,
and removes the month and year directories left empty. It refuses to run without trusted
time and logs one line with the counts.

Host tests: `test/test_forward_only_guard`.

## Recording 15-minute rows

`src/modules/QuarterHourLogger.{h,cpp}` is ChartsHistory's interval listener. It runs only
when the setting `history.log_enabled` (`/config.json`, key `history.log_enabled`) is on;
the setting ships off, and a missing key keeps it off. Turning it on from the device and
the web page arrives with the history settings later in the stack; until then it can only
be set in `/config.json`.

- It adds the three five-minute intervals of each UTC quarter hour together with
  `HistoryAggregate::combine`, so the row's sum, count, low and high are exact, and the low
  and high times are the interval start plus the second ChartsHistory reported.
- A quarter is written when its third interval arrives, when an interval of a later
  quarter arrives, or, from the main loop's `poll()`, once trusted time is five minutes past
  the quarter's end (ChartsHistory completes an interval when the next one begins).
- A quarter without any valid metric gets no row. An interval for a quarter already
  written is refused and logged.
- If the optional gas sensor type changes within a quarter, the earlier gas readings of
  that quarter are dropped and logged (gases are never mixed, as in ChartsHistory).
- Rows go to the UTC day file through the forward-only rule; a new file starts with the
  header. A power cut loses at most the unwritten quarter (up to 15 minutes).
- A row whose write fails is not dropped: it stays in memory and is retried by the first
  `poll()` at least 10 seconds after the failure (`kRetryMs`), as ChartsHistory retries its
  own saves. Quarters keep being collected meanwhile and wait behind it; once a write
  works, every waiting row is written oldest first and recording goes on as before. The
  state stays `WriteError` until then, so the alert bar keeps saying "SD card error –
  history not saved".
- At most 4 rows wait (`kMaxWaitingRows`, one hour, about 1.8 KB of RAM). One more loses
  the oldest waiting row; the loss is logged, counted (`rows_lost`) and its quarters
  kept (`lost_first_epoch`, `lost_last_epoch`), and the storage health says which
  quarters were lost (below). A row that can never be written (no valid date, cannot be
  encoded) counts as lost too. Waiting rows survive a card swap and go to the new card
  (forward-only rule); switching the log off drops them with the open quarter.
- When the card becomes ready it is prepared once: torn-tail repair of the newest file,
  then the newest row's time for the forward-only rule. A newest file that cannot be read
  stops recording with a write error rather than being overtaken.

`status()` is typed for the storage status and the alert bar that come later in the stack:
`Off`, `NoCard`, `Recording`, `ClockBehind` (with the last row's time) or `WriteError`
(with the storage failure kind), plus counters of rows written and quarters refused,
the number of rows waiting for a retry, and the lost rows with their first and last
quarter.

Host tests: `test/test_quarter_hour_logger` (default off, exact row from three intervals,
gaps and the poll close, restart mid-quarter with torn tail, clock behind, UTC midnight
file switch, no card and write failure, optional gas change, single listener, a failed
row retried after 10 seconds and not sooner, rows collected while failing written in
order, a full waiting list losing the oldest and naming it, switching off drops the
waiting rows).

## One derivation for every summary

`src/modules/HistoryBucket.{h,cpp}` is the only code that turns finer records into a
coarser bucket: hours, local days and week levels from 15-minute rows, and chart lines
resampled from those. `Builder::begin(start, end)` opens a bucket for the UTC interval
`[start, end)`; `add` takes 15-minute rows or other summary records in time order and
combines each metric exactly. `deriveBucket` does the same for rows already in memory.

- Only records lying wholly inside the bucket count; others are `Outside` and counted,
  which is normal when scanning a whole file.
- A record that starts before the previous one ended is `OutOfOrder` and an empty or
  reversed interval is `Invalid`; both are refused and logged.
- A partial bucket keeps its real sample count and the number of records it combined
  (`source_records`), so a chart can tell a short hour from a full one.
- Low and high keep the earliest UTC second they were reached, through every level.
- When the optional gas sensor type changes inside a bucket, the newer gas replaces the
  earlier part (`HistoryAggregates::mergeNewer`, the same rule the 15-minute logger
  uses), counted in `Stats::gas_replaced` and logged.

Host tests: `test/test_history_bucket` (brute force over raw samples, hours-then-3-hours
equals direct, partial bucket, refused records, gas change).

## Hourly summaries

`src/modules/HourlySummary.{h,cpp}` defines the hourly level: one record per UTC hour in
`/aura/history/hourly/YYYY-MM.csv`, named by the UTC year and month. The records are
written by `src/modules/SummaryWriter.{h,cpp}`, which every summary level shares, through
`src/modules/SummaryAppender.{h,cpp}` (torn-tail repair, forward-only rule, header on a new
file). Summary files use the span layout of the row codec: the same columns with an
exclusive `end_utc` after the start, and low/high seconds counted from the record start.

- The writer listens to the 15-minute logger's rows and runs only while
  `history.log_enabled` is on. Each row is combined into its hour by `HistoryBucket`
  (the one derivation); an hour is written when its last quarter arrives, when a row of a
  later hour arrives, or from `poll()` ten minutes after the hour ends if its last quarter
  never came. An hour without any data gets no record.
- When the card becomes ready it is prepared once, after the 15-minute logger: the newest
  hourly file is repaired and read, and every hour missing after its last record is rebuilt
  from the 15-minute files, so a reboot or power cut leaves no hole the 15-minute rows can
  fill. Rebuilt records are identical to live ones (same code path). After a failed write
  or preparation the next try waits 10 seconds (as the 15-minute logger); nothing is lost
  meanwhile, since the missing records are rebuilt from the 15-minute files.
- A newest hourly file whose header is not a summary header is removed and rebuilt from
  the 15-minute rows of that month. Bad lines elsewhere are skipped and logged by the
  shared reader.
- `readRange(start, end)` returns the records starting in `[start, end)` from every UTC
  month file the range touches, so a local calendar month reads from up to two files.

Host tests: `test/test_hourly_summary` (span layout round trip, live hour from logged
quarters, boot rebuild equals live and continues the open hour, damaged file rebuilt, close
without a last quarter, range across two UTC month files).

## Daily summaries

`src/modules/DailySummary.{h,cpp}` defines the daily level: one record per **local**
calendar day in `/aura/history/days/YYYY.csv`, named by the local year, written by the
shared `SummaryWriter`. Each record stores its own UTC `[start, end)`. Every time zone the
device offers is a whole number of quarter hours from UTC, so a local day is a whole number
of 15-minute rows: 96 normally, 92 or 100 on a daylight-saving change day.

- The day containing a quarter is found with the time zone in effect now (`localtime`,
  `mktime`), so DST days come out 23 or 25 hours long without special cases.
- Time-zone change: finished days are never rewritten. If the zone changes while a day is
  open, that day keeps its start and ends at the next local midnight of the new zone. If a
  change makes the next day start before the last written one ended, the next day starts
  where the last one ended, so records never overlap.
- `readYear(year)` returns that local year's records in time order.

`SummaryWriter` applies these two rules to every level; for the UTC levels (hourly,
weekly) the grouping never changes, so they never trigger.

Host tests: `test/test_daily_summary` (local day bounds and file, 92/100-quarter DST days,
DST day as one exact record, zone change inside a day and between days, boot rebuild equal
to the derivation).

## Week ladder

`src/modules/WeeklySummary.{h,cpp}` keeps the records the lifetime chart reads:
`/aura/history/weeks/w1.csv` with one-week UTC buckets, and `w2.csv`, `w4.csv`, ... with
2, 4, ... weeks. Every level is anchored at Monday 2026-01-05 00:00 UTC, so each coarser
bucket is exactly two buckets of the level below.

- `w1` is written from the 15-minute rows by the shared `SummaryWriter` (live, plus the
  rebuild at preparation), like the hourly and daily levels.
- A level of 2N weeks starts once level N has more than 300 records (`kMaxPointsPerLevel`),
  so the finest level that fits the whole lifetime never needs more than about 300 points.
- Coarser levels are built from the level below through `HistoryBucket` (exact), one
  complete bucket at a time, from the main loop whenever `w1` gains a record. They never
  depend on the 15-minute files, so they survive when old 15-minute files are deleted.

Host tests: `test/test_week_ladder` (Monday anchor and alignment, one-week record from
15-minute rows, no coarser level at 300 records, exact 2-week level above 300 with the
pending last bucket, level keeps updating once started).

## Both daily histories: the upstream one always runs

`src/modules/LongHistory.{h,cpp}` holds the whole long-term history (15-minute logger,
hourly, daily and weekly writers, week ladder) and the web operations on it. It only adds
to the upstream daily history:

- The upstream daily history (`DailyExtremaHistory`, `daily.csv` and `current_day.*.bin`)
  always runs, exactly as upstream, whether the history log is on or off. `main.cpp`
  starts it unconditionally and its web routes are unchanged.
- The long-term history runs beside it while `history.log_enabled` is on. Both write
  the card through the SD card manager's one file lock, so their writes never
  interleave.

Starting and stopping the log (at once, no restart; `FeatureSettings`, from the device
page and the web page alike):

- At start the long-term history is attached to the charts whether the log is on or not,
  so turning it on later needs no restart. If that attach fails (logged), turning the
  log on is refused with "The history log could not start on this device (see the device
  log). Nothing was changed." (HTTP 500), and the device note says "The history log could
  not start. See the device log." (`MsgMoreLogFailed`).
- **On:** `LongHistory::setEnabled(true)`; it prepares the card on its next poll as it
  does after a start.
- **Off:** `LongHistory::setEnabled(false)`: the writers stop and hold no file open; the
  quarter, hour, day and week still in memory are dropped, as at a restart (the 15-minute
  rows already on the card are kept, and the summaries are rebuilt from them when the log
  is turned on again).
- A clear running holds the long-term history, so a switch then is refused, both pages
  say "The history is busy ..." (HTTP 503; `MsgMoreLogBusy`) and nothing is saved. A
  switch that fails after the save puts the stored settings back.

Web routes:

| Route | Behaviour |
|---|---|
| `GET /api/history/daily.csv`, `GET /api/history/current-day.csv` | The upstream files, as upstream, log on or off. |
| `GET /api/history/daily/status` | As upstream; while the log runs it also has `long_history.first_day`, the earliest local day of any long-term record, and `long_history.storage`, the storage status ("On the web page", below). |
| `POST /api/history/clear` | Exactly as upstream (deletes `daily.csv` and `current_day.*.bin`), log on or off. It never touches the long-term log: `/aura/history/15min/`, `hourly/`, `days/` and `weeks/` are kept. |
| `POST /api/history/current-day/clear` | As upstream (today's state). While the log runs it first deletes everything long-term from today's local midnight on: today's 15-minute rows (in up to two UTC-named files) and every summary record that contains any of them; the summaries are then rebuilt from the 15-minute rows that remain. Earlier days are untouched. |
| `POST /api/history/future/clear` | Long-term only; 409 "The long-term history log is off" when it is not running. |

Nothing on the device or the web page deletes the whole long-term log: "Clear history"
leaves it alone (Daniel's decision, Dec 26, 2026: it would throw away months or years of
data). In the current-day clear the long-term part runs first: when it refuses
("Long-term history is busy; try again", 503; "Device time is not set; today is
unknown", 409) nothing is deleted, the upstream part included. Both clear routes answer
`{success, files:[{path, existed, removed, ok}]}` listing the upstream files and, for the
current-day clear with the log on, each long-term cut file; any failure gives
`success: false` and HTTP 500. The dashboard confirms:

- Clear history, log on or off: "Delete daily CSV and current day history?" (upstream).
- Clear current day, log off: "Delete current day history snapshot?" (upstream).
- Clear current day, log on: "Delete current day history snapshot and today's long-term
  history? Earlier days are kept."

A long-term clear stops its writers (dropping the quarter, hour, day and week in
progress), changes the files, then starts them again; the main loop skips long-term
history work meanwhile.

Host tests: `test/test_daily_histories_together` (both histories on two threads leave
byte for byte the files they leave one after the other; a held card lock holds both;
the log off and on again never stops the upstream history; no card, no writes),
`test/test_long_history` (the first day is the earliest local day, clear today across two UTC files with summaries rebuilt,
operations refused when off), `test/test_feature_settings` (clear history keeps every
long-term file with the log on, busy and off), `scripts/tests/dashboard-sd-recovery.test.mjs` (the clear history confirm is
upstream's; the current-day confirm with the log on and off).

## Glyphs

The long-term history alerts use an en dash (U+2013) and the month and year charts put
‹ › (U+2039/U+203A) either side of the chart title. Both are drawn with the 18 px
JetBrains Mono font, so the three code points are in `jet_reg_18`'s symbols in
`ui/aura-lvgl.eez-project`, and `src/ui/ui_font_jet_reg_18.c` was regenerated with EEZ
Studio 0.27.1's bundled lv_font_conv 1.5.3 using the options recorded in its header
plus the three symbols (the only other change is the recorded output path).
`tools/check_ui_font_coverage.py` requires them.

## Storage health

`src/modules/StorageHealth.{h,cpp}` turns the state of the card and the writers into one
verdict (pure), in this order: `Off` (log off), `NoCard`, `RecordingStopped` (card full
and either the full action is "stop recording" or there is nothing left to delete),
`WriteError` (with its failure kind), `ClockBehind`, `Full` (deleting the oldest detail),
`LowSpace` (fewer than 30 days left), `Ok`.

When 15-minute rows were lost (above), the verdict becomes `RowsLost` with the first and
last lost quarter, replacing `Ok`, `WriteError`, `ClockBehind`, `Full` and `LowSpace` (but
not `Off`, `NoCard` or `RecordingStopped`). It stays until the log is switched off, a long-term clear runs
(current day or future-dated) or the device restarts, so a loss is never hidden by a later recovery.
Card-full deletion still acts on the verdict without it.

When an older-format file was met ("Older-format files" above), the verdict becomes
`OldFormat` naming the file, replacing every verdict but `Off` and `NoCard`. It stays
until the log is switched off or the device restarts.

- The card is full when less than one day's data fits, or a write failed for lack of
  space.
- Days left = free bytes / bytes per day, where bytes per day is measured on the card:
  the mean size of the last complete days' 15-minute files (up to 7), plus 24 hourly
  records and one daily record at their measured mean length. Until one day is
  complete the rate is unknown and no low-space alert is shown.

Host tests: `test/test_storage_health`.

## Card full and history settings

Two settings, both under `history` in the config and on the web page (System tab, SD
history, `GET`/`POST /api/history/settings`; the POST needs both fields and refuses any
other field):

- `log_enabled` (default off): the long-term history log, started or stopped at once
  (above). The GET also says `log_running` and `log_failed` (saved on but not running,
  because it could not start; the page then says so). Turning it on needs a ready SD card: without one the POST answers 409 with
  `"error_code":"card_required"` and saves nothing. Turning it off also turns off the
  Month, Year and Lifetime chart ranges, which are drawn from it, and turning one of those
  on turns the log on ([CHARTS_HISTORY.md](CHARTS_HISTORY.md)); the POST answers with the
  chart settings too, as `charts`.
- `full_action` (default `auto_delete`): what happens when the card is full (less than
  one day's data fits, or a write failed for lack of space). Applied at once.
- Both also have switches on the device (Settings › MORE ›,
  [SETTINGS_MORE.md](SETTINGS_MORE.md)), saved through the same `FeatureSettings`
  function as the web page, and the device shows the same notes.
  - `auto_delete` removes the oldest whole month of 15-minute files
    (`15min/YYYY/MM`), never the current UTC month and never a summary, so the month,
    year and lifetime charts keep their data. After a deletion nothing more is deleted
    until the free-space reading changes or another row is written. When only the
    current month is left, recording stops.
  - `stop_recording` deletes nothing and stops recording.
  - While stopped, five-minute intervals are not recorded and the verdict is
    `RecordingStopped`; recording resumes by itself once a day's data fits again.
  - If deleting the oldest month fails, the verdict is `WriteError` with the failure
    kind, never `Full`.
- Bytes per day for the storage verdict: the 15-minute files of the last 7 complete UTC
  days are measured; an hourly or daily record is taken as one 15-minute row (the
  measured mean) plus its 11-byte end time, not measured from the summary files.

"Clear future-dated history" (`POST /api/history/future/clear`, shown only while the
log runs) is for a clock that was once set ahead: it removes every 15-minute row that
starts after now and every summary record that ends after now (later summary files go
whole), then rebuilds. It refuses (409) unless the clock was trusted at the last poll,
so a wrong clock can never delete real history.

Host tests: `test/test_long_history`, `test/test_storage_manager_save`,
`test/test_web_route_registry`, `scripts/tests/dashboard-sd-recovery.test.mjs`.

## Alert-bar messages

While the long-term history log is on, the storage verdict is one more line of the alert
bar on the main screen, rotated with the sensor messages every 5 seconds
(`src/ui/StorageStatusMessage.{h,cpp}`, shown by `UiController::update_status_message`):

| Verdict | Text |
|---|---|
| `NoCard` | No SD card – history off |
| `LowSpace` | SD card: about N days left |
| `Full` | SD card full – deleting oldest detail |
| `RecordingStopped` | SD card full – recording stopped |
| `ClockBehind` | Clock behind – recording paused |
| `WriteError` | SD card error – history not saved |
| `RowsLost` | SD card error – history 09:00–10:00 lost |
| `OldFormat` | Old-format history file, not read: /aura/history/15min/2026/12/2026-12-27.csv |

The `RowsLost` times run from the start of the first lost quarter to the end of the last,
in local time; a time not on today's local date carries its date (`MM-DD HH:MM`).

`Off` and `Ok` show nothing. When deleting the oldest detail fails, the verdict is
`WriteError`, never "deleting oldest detail". The line has no severity: it does not
change the header colour and does not wake the backlight. With no sensor message it
replaces "Fresh Air - All Good", as any single message does.

The texts are in all 11 UI languages (`src/ui/strings/UiStrings.*.inc`, keys
`MsgStorage*`); the 10 non-English ones are machine translations awaiting review. The
en dash is in `ui_font_jet_reg_14` and `ui_font_jet_reg_18`; the Chinese and Japanese
subsets were regenerated with `tools/generate_ui_font_subset.py`, keeping every glyph
they had and adding those of the new texts, and `tools/check_ui_font_coverage.py`
passes. Noto Sans JP is not in the repo: the Regular instance (`wght=400`) of Google
Fonts' `NotoSansJP[wght].ttf` reproduces the committed subsets' glyph data exactly.

Host tests: `test/test_storage_status_message`.

### On the web page

While the log runs, `GET /api/history/daily/status` also carries `long_history.storage`:
`state` (the verdict, snake case), `text` (the alert-bar line in English, or `OK`) and
`level` (`error` for `NoCard`, `WriteError`, `RecordingStopped`, `ClockBehind`,
`RowsLost` and `OldFormat`; `warn` for `Full` and `LowSpace`; else `ok`). The System tab's SD History
panel shows it as "History log", in red for errors and amber for warnings; the row is
hidden while the log is off, so the page is as upstream. Host tests:
`scripts/tests/dashboard-sd-recovery.test.mjs`.
