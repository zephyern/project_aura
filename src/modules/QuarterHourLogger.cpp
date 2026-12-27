// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "modules/QuarterHourLogger.h"

#include <Arduino.h>

#include "config/AppConfig.h"
#include "core/LocalDate.h"
#include "core/DerivedMetrics.h"
#include "core/Logger.h"
#include "modules/ForwardOnlyGuard.h"
#include "modules/HistoryAggregate.h"
#include "modules/LongHistoryFiles.h"

namespace {

constexpr const char *kTag = "History";
constexpr uint32_t kQuarter = QuarterHourRow::kQuarterSeconds;
constexpr uint32_t kLastSlotOffset = kQuarter - ChartsHistory::kStepSeconds;

} // namespace

QuarterHourLogger::QuarterHourLogger(DailyHistoryStorage &storage) : storage_(storage) {}

void QuarterHourLogger::setEnabled(bool enabled) {
    if (enabled == enabled_) return;
    enabled_ = enabled;
    open_ = false;
    prepared_ = false;
    retry_pending_ = false;
    waiting_head_ = 0;
    waiting_count_ = 0;
    closed_start_ = 0;
    status_ = Status{};
    status_.state = enabled ? State::NoCard : State::Off;
}

bool QuarterHourLogger::attach(ChartsHistory &history) {
    return history.setIntervalListener(&QuarterHourLogger::intervalThunk, this);
}

void QuarterHourLogger::intervalThunk(const ChartsHistory::CompletedInterval &interval,
                                      void *context) {
    static_cast<QuarterHourLogger *>(context)->onInterval(interval);
}

void QuarterHourLogger::fail(DailyStorageFailureKind kind) {
    status_.state = State::WriteError;
    status_.failure_kind = kind;
    // A failed append may have left part of a row: repair before the next one.
    prepared_ = false;
    retry_pending_ = true;
    failed_at_ms_ = millis();
}

bool QuarterHourLogger::prepare() {
    uint32_t day = 0;
    const LongHistoryFiles::FindResult found = LongHistoryFiles::findNewestQuarterFile(storage_, day);
    if (found == LongHistoryFiles::FindResult::Failed) {
        fail(storage_.lastFailureKind());
        return false;
    }
    uint32_t last = 0;
    if (found == LongHistoryFiles::FindResult::Found) {
        char path[LongHistoryFiles::kPathCapacity];
        if (!LongHistoryFiles::quarterFilePath(day, path)) {
            fail(DailyStorageFailureKind::Invalid);
            return false;
        }
        // An older-format file is refused before anything touches it: no
        // repair, no row (docs/LONG_HISTORY.md, "Older-format files").
        switch (LongHistoryFiles::checkHeader(storage_, path, false)) {
            case LongHistoryFiles::HeaderCheck::OldFormat:
                fail(DailyStorageFailureKind::Invalid);
                return false;
            case LongHistoryFiles::HeaderCheck::Failed:
                fail(storage_.lastFailureKind());
                return false;
            case LongHistoryFiles::HeaderCheck::Current:
            case LongHistoryFiles::HeaderCheck::BadFile: // a torn header: repaired below
                break;
        }
        String header;
        QuarterHourRow::appendHeader(header);
        size_t removed = 0;
        if (LongHistoryFiles::repairTail(storage_, path, header.c_str(), removed) ==
            LongHistoryFiles::RepairResult::Failed) {
            fail(storage_.lastFailureKind());
            return false;
        }
        const ForwardOnlyGuard::LastResult read = ForwardOnlyGuard::lastQuarterEpoch(storage_, path, last);
        if (read == ForwardOnlyGuard::LastResult::Unsupported ||
            read == ForwardOnlyGuard::LastResult::Failed) {
            // An unreadable newest file must not be appended to or overtaken
            // silently; it needs attention (or Clear history).
            LOGE(kTag, "cannot read the last row of %s; long-term history not recording", path);
            fail(read == ForwardOnlyGuard::LastResult::Unsupported ? DailyStorageFailureKind::Invalid
                                                                   : storage_.lastFailureKind());
            return false;
        }
    }
    status_.last_epoch = last;
    status_.failure_kind = DailyStorageFailureKind::None;
    status_.state = State::Recording;
    prepared_ = true;
    retry_pending_ = false;
    return true;
}

void QuarterHourLogger::poll(time_t now, bool time_trusted) {
    if (!enabled_) return;
    if (!storage_.isReady()) {
        // Another card may be inserted: prepare it from scratch, at once. The
        // waiting rows stay and go to it.
        prepared_ = false;
        retry_pending_ = false;
        open_ = false;
        closed_start_ = 0;
        status_.state = State::NoCard;
        return;
    }
    if (open_ && time_trusted && now > Config::TIME_VALID_EPOCH &&
        static_cast<uint64_t>(now) >=
            static_cast<uint64_t>(quarter_.start_epoch) + kQuarter + kCloseGraceSeconds) {
        closeQuarter();
    }
    if (retry_pending_ && static_cast<uint32_t>(millis() - failed_at_ms_) < kRetryMs) return;
    if (!prepared_ && !prepare()) return;
    writeWaiting();
}

void QuarterHourLogger::openQuarter(uint32_t start) {
    quarter_ = QuarterHourRow::Row{};
    quarter_.start_epoch = start;
    open_ = true;
}

void QuarterHourLogger::onInterval(const ChartsHistory::CompletedInterval &interval) {
    // While a failed write waits for its retry, quarters keep being collected.
    if (!enabled_ || (!prepared_ && !retry_pending_)) return;
    const ChartsHistory::Entry &e = interval.entry;
    const uint32_t start = e.start_epoch - e.start_epoch % kQuarter;
    // A late interval of a quarter already written (or closed by poll()).
    if (!open_ && closed_start_ != 0 && start <= closed_start_) {
        ++status_.quarters_refused;
        LOGW(kTag, "interval %u arrived after its quarter %u was closed; not recorded",
             static_cast<unsigned>(e.start_epoch), static_cast<unsigned>(start));
        return;
    }
    if (open_ && start < quarter_.start_epoch) {
        ++status_.quarters_refused;
        LOGW(kTag, "interval %u is older than the open quarter %u; not recorded",
             static_cast<unsigned>(e.start_epoch), static_cast<unsigned>(quarter_.start_epoch));
        return;
    }
    if (open_ && start > quarter_.start_epoch) closeQuarter();
    if (!open_) openQuarter(start);

    for (int m = 0; m < ChartsHistory::kMetricCount; ++m) {
        if (!(e.valid_mask & ChartsHistory::metricBit(static_cast<ChartsHistory::Metric>(m))) ||
            e.samples[m] == 0) {
            continue;
        }
        HistoryAggregate add;
        add.sum = interval.sums[m];
        add.count = e.samples[m];
        add.min = e.minimum[m];
        add.max = e.maximum[m];
        add.min_epoch = e.start_epoch + interval.min_second[m];
        add.max_epoch = e.start_epoch + interval.max_second[m];
        if (m == ChartsHistory::METRIC_OPTIONAL_GAS) {
            if (e.optional_gas_type == 0) {
                LOGW(kTag, "optional gas samples at %u without a gas type; not recorded",
                     static_cast<unsigned>(e.start_epoch));
                continue;
            }
            add.source = e.optional_gas_type;
        } else if (m == ChartsHistory::METRIC_OUTDOOR_TEMP) {
            add.source = e.outdoor_source;  // validEntry() guarantees a known source
        }
        HistoryAggregate &into = quarter_.metrics[m];
        const uint8_t previous_source = into.source;
        const HistoryMergeResult r = HistoryAggregates::mergeNewer(into, add);
        if (r == HistoryMergeResult::Replaced) {
            LOGW(kTag, "metric %d source changed from %u to %u in quarter %u; earlier part dropped", m,
                 static_cast<unsigned>(previous_source), static_cast<unsigned>(add.source),
                 static_cast<unsigned>(quarter_.start_epoch));
        } else if (r == HistoryMergeResult::CountOverflow) {
            LOGE(kTag, "sample count overflow in quarter %u; interval dropped",
                 static_cast<unsigned>(quarter_.start_epoch));
        }
    }
    // The derived readings: one value per 5-minute interval, calculated from
    // its averages exactly as the 1h/3h/24h charts calculate them, so every
    // period shows the same numbers (docs/LONG_HISTORY.md).
    for (int d = 0; d < DerivedMetrics::kCount; ++d) {
        const DerivedMetrics::Value v = DerivedMetrics::fromEntry(e, static_cast<DerivedMetrics::Id>(d));
        if (v.status != DerivedMetrics::Status::Ok) continue; // missing input: a gap
        HistoryAggregate add;
        add.sum = v.value;
        add.count = 1;
        add.min = v.value;
        add.max = v.value;
        add.min_epoch = e.start_epoch;
        add.max_epoch = e.start_epoch;
        if (HistoryAggregates::mergeNewer(quarter_.metrics[ChartsHistory::kMetricCount + d], add) ==
            HistoryMergeResult::CountOverflow) {
            LOGE(kTag, "derived count overflow in quarter %u; interval dropped",
                 static_cast<unsigned>(quarter_.start_epoch));
        }
    }
    if (e.start_epoch == quarter_.start_epoch + kLastSlotOffset) closeQuarter();
}

void QuarterHourLogger::closeQuarter() {
    open_ = false;
    closed_start_ = quarter_.start_epoch;
    bool any = false;
    for (const HistoryAggregate &a : quarter_.metrics) any = any || !a.empty();
    if (!any) return; // a quarter without data gets no row
    enqueue(quarter_);
    // While a retry is pending the row waits for it (poll()).
    if (prepared_ && !retry_pending_) writeWaiting();
}

void QuarterHourLogger::recordLost(uint32_t start) {
    ++status_.rows_lost;
    if (status_.lost_first_epoch == 0 || start < status_.lost_first_epoch) status_.lost_first_epoch = start;
    if (start > status_.lost_last_epoch) status_.lost_last_epoch = start;
}

void QuarterHourLogger::dropWaitingHead() {
    waiting_head_ = static_cast<uint8_t>((waiting_head_ + 1) % kMaxWaitingRows);
    --waiting_count_;
}

void QuarterHourLogger::enqueue(const QuarterHourRow::Row &row) {
    if (waiting_count_ == kMaxWaitingRows) {
        const uint32_t lost = waiting_[waiting_head_].start_epoch;
        recordLost(lost);
        dropWaitingHead();
        LOGE(kTag, "SD card error: %u quarters waiting to be written; quarter %u lost",
             static_cast<unsigned>(kMaxWaitingRows), static_cast<unsigned>(lost));
    }
    waiting_[(waiting_head_ + waiting_count_) % kMaxWaitingRows] = row;
    ++waiting_count_;
}

void QuarterHourLogger::writeWaiting() {
    while (waiting_count_ != 0 && prepared_) {
        const QuarterHourRow::Row &row = waiting_[waiting_head_];
        switch (writeRow(row)) {
            case WriteOutcome::Written:
                for (const RowListenerSlot &slot : row_listeners_) {
                    if (slot.fn) slot.fn(row, slot.context);
                }
                dropWaitingHead();
                break;
            case WriteOutcome::Refused:
                dropWaitingHead();
                break;
            case WriteOutcome::Unwritable:
                recordLost(row.start_epoch);
                dropWaitingHead();
                break;
            case WriteOutcome::Failed:
                LOGW(kTag, "quarter %u not written; %u quarters wait for the retry in %u s",
                     static_cast<unsigned>(row.start_epoch), static_cast<unsigned>(waiting_count_),
                     static_cast<unsigned>(kRetryMs / 1000));
                return;
        }
    }
}

QuarterHourLogger::WriteOutcome QuarterHourLogger::writeRow(const QuarterHourRow::Row &row) {
    const ForwardOnlyGuard::Decision d = ForwardOnlyGuard::accept(status_.last_epoch, row.start_epoch);
    if (d.verdict == ForwardOnlyGuard::Verdict::ClockBehind) {
        ++status_.quarters_refused;
        status_.state = State::ClockBehind;
        LOGW(kTag, "quarter %u not after the last row %u: clock behind, not recorded",
             static_cast<unsigned>(row.start_epoch), static_cast<unsigned>(d.last_epoch));
        return WriteOutcome::Refused;
    }
    uint32_t day = 0;
    char path[LongHistoryFiles::kPathCapacity];
    if (!LocalDate::utcDayKey(row.start_epoch, day) || !LongHistoryFiles::quarterFilePath(day, path)) {
        LOGE(kTag, "quarter %u has no valid UTC date; lost", static_cast<unsigned>(row.start_epoch));
        status_.state = State::WriteError;
        status_.failure_kind = DailyStorageFailureKind::Invalid;
        return WriteOutcome::Unwritable;
    }
    String text;
    bool exists = false;
    size_t size = 0;
    if (!storage_.fileInfo(path, exists, size)) {
        fail(storage_.lastFailureKind());
        return WriteOutcome::Failed;
    }
    if (!exists || size == 0) {
        QuarterHourRow::appendHeader(text);
    } else {
        // Never append to a file of another format: an older-format file is
        // refused and named on the alert bar (docs/LONG_HISTORY.md).
        switch (LongHistoryFiles::checkHeader(storage_, path, false)) {
            case LongHistoryFiles::HeaderCheck::Current:
                break;
            case LongHistoryFiles::HeaderCheck::OldFormat:
            case LongHistoryFiles::HeaderCheck::BadFile:
                LOGE(kTag, "%s is not appendable; quarter %u kept for the retry", path,
                     static_cast<unsigned>(row.start_epoch));
                fail(DailyStorageFailureKind::Invalid);
                return WriteOutcome::Failed;
            case LongHistoryFiles::HeaderCheck::Failed:
                fail(storage_.lastFailureKind());
                return WriteOutcome::Failed;
        }
    }
    const QuarterHourRow::EncodeResult encoded = QuarterHourRow::appendRow(row, text);
    if (encoded != QuarterHourRow::EncodeResult::Ok) {
        LOGE(kTag, "quarter %u could not be encoded (%u); lost", static_cast<unsigned>(row.start_epoch),
             static_cast<unsigned>(encoded));
        status_.state = State::WriteError;
        status_.failure_kind = DailyStorageFailureKind::Invalid;
        return WriteOutcome::Unwritable;
    }
    if (!storage_.appendText(path, text.c_str())) {
        LOGW(kTag, "append to %s failed; quarter %u kept for the retry", path,
             static_cast<unsigned>(row.start_epoch));
        fail(storage_.lastFailureKind());
        return WriteOutcome::Failed;
    }
    status_.last_epoch = row.start_epoch;
    status_.failure_kind = DailyStorageFailureKind::None;
    status_.state = State::Recording;
    ++status_.rows_written;
    return WriteOutcome::Written;
}

bool QuarterHourLogger::addRowListener(RowListener listener, void *context) {
    if (!listener) return false;
    for (const RowListenerSlot &slot : row_listeners_) {
        if (slot.fn == listener && slot.context == context) return false;
    }
    for (RowListenerSlot &slot : row_listeners_) {
        if (!slot.fn) {
            slot.fn = listener;
            slot.context = context;
            return true;
        }
    }
    return false;
}
