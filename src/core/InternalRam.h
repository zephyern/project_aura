// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// The internal RAM numbers that matter when Wi-Fi, DNS or a weather check
// fail with no_memory: what is free, the largest piece that can be handed out
// in one go, and the lowest "free" seen since start-up (docs/MEMORY.md).
//
// read() asks ESP-IDF's heap; native tests use Snapshot directly.

#include <stddef.h>
#include <stdint.h>

namespace InternalRam {

struct Snapshot {
    uint32_t free = 0;
    uint32_t largest = 0;
    uint32_t min_free = 0;
    uint32_t psram_free = 0;
};

// Below either line the System Log gets a warning every check. A TLS session
// with its buffers in internal RAM needed one ~17 KB piece; lwIP, DNS and a
// web reply need a few KB each.
constexpr uint32_t kLowFreeBytes = 40U * 1024U;
constexpr uint32_t kLowLargestBytes = 20U * 1024U;
// How often the main loop checks (and writes the line).
constexpr uint32_t kCheckIntervalMs = 15UL * 60UL * 1000UL;

inline bool low(const Snapshot &s) { return s.free < kLowFreeBytes || s.largest < kLowLargestBytes; }

// "int free=61234 largest=28672 min=40120 psram free=6123456"
size_t format(const Snapshot &s, char *out, size_t capacity);

#if !defined(UNIT_TEST)
Snapshot read();

// Every kCheckIntervalMs: one line in the log, a warning when low() so it
// shows on the device's System Log, otherwise Info (web log and serial).
class Watch {
public:
    void poll(uint32_t now_ms);

private:
    bool started_ = false;
    uint32_t last_ms_ = 0;
};

// Logs "<what>: int free a->b largest c->d" at Info around a step that may
// take internal RAM (the SD mount, a long-history chart load).
void logChange(const char *tag, const char *what, const Snapshot &before, const Snapshot &after);
#endif

}  // namespace InternalRam
