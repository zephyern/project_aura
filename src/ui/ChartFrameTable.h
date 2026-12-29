// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <stddef.h>

// Each sensor chart's left and right edges as the layout made them, before the
// value scale moved its left edge (docs/CHARTS_HISTORY.md, "Value axis").
//
// Until Dec 29, 2026 the table only ever grew: the sensor screen (12 charts)
// is deleted when you leave it and built again with new chart objects the
// next time, so the second visit filled the 16 slots and every chart after
// that logged "no room to remember chart 17's edges" and lost its value
// scale. A deleted chart's slot could also be matched by a new chart that
// LVGL happened to put at the same address, handing it someone else's edges.
// Now a chart's entry is forgotten when the chart is deleted
// (UiController::on_chart_frame_deleted_cb, LV_EVENT_DELETE).
//
// Keyed by an opaque pointer so host tests need no LVGL.
template <typename Frame, size_t Count>
class ChartFrameTable {
public:
    static constexpr size_t kCount = Count;

    // The remembered frame for this chart, or nullptr.
    const Frame *find(const void *chart) const {
        if (!chart) return nullptr;
        for (const Entry &entry : entries_) {
            if (entry.chart == chart) return &entry.frame;
        }
        return nullptr;
    }

    // Remembers a new chart's frame. False when every slot holds a live chart.
    bool add(const void *chart, const Frame &frame) {
        if (!chart) return false;
        Entry *free_entry = nullptr;
        for (Entry &entry : entries_) {
            if (entry.chart == chart) {
                entry.frame = frame;
                return true;
            }
            if (!entry.chart && !free_entry) free_entry = &entry;
        }
        if (!free_entry) return false;
        free_entry->chart = chart;
        free_entry->frame = frame;
        return true;
    }

    // The chart was deleted: free its slot.
    void forget(const void *chart) {
        if (!chart) return;
        for (Entry &entry : entries_) {
            if (entry.chart == chart) entry = Entry{};
        }
    }

    size_t size() const {
        size_t n = 0;
        for (const Entry &entry : entries_) {
            if (entry.chart) ++n;
        }
        return n;
    }

private:
    struct Entry {
        const void *chart = nullptr;
        Frame frame{};
    };
    Entry entries_[Count] = {};
};
