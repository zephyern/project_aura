// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/InternalRam.h"

#include <stdio.h>

#if !defined(UNIT_TEST)
#include <esp_heap_caps.h>
#include <sdkconfig.h>

#include "core/Logger.h"

// sdkconfig.defaults.idf61 asks for this, but an sdkconfig.idf61.<profile>
// made before that keeps its old choice; stop rather than ship TLS buffers
// back in internal RAM without anyone noticing.
#if !CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC
#error "TLS buffers must be in PSRAM: delete sdkconfig.idf61.<profile> and build again (docs/MEMORY.md)"
#endif
#endif

namespace InternalRam {

size_t format(const Snapshot &s, char *out, size_t capacity) {
    if (!out || capacity == 0) return 0;
    const int n = snprintf(out, capacity, "int free=%lu largest=%lu min=%lu psram free=%lu",
                           static_cast<unsigned long>(s.free), static_cast<unsigned long>(s.largest),
                           static_cast<unsigned long>(s.min_free), static_cast<unsigned long>(s.psram_free));
    if (n < 0) {
        out[0] = '\0';
        return 0;
    }
    return static_cast<size_t>(n) < capacity ? static_cast<size_t>(n) : capacity - 1;
}

#if !defined(UNIT_TEST)

Snapshot read() {
    constexpr uint32_t kInternal = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    Snapshot s;
    s.free = heap_caps_get_free_size(kInternal);
    s.largest = heap_caps_get_largest_free_block(kInternal);
    s.min_free = heap_caps_get_minimum_free_size(kInternal);
    s.psram_free = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    return s;
}

void Watch::poll(uint32_t now_ms) {
    if (started_ && now_ms - last_ms_ < kCheckIntervalMs) return;
    started_ = true;
    last_ms_ = now_ms;
    const Snapshot s = read();
    char text[96];
    format(s, text, sizeof(text));
    if (low(s)) {
        Logger::log(Logger::Warn, "Mem", "internal RAM low: %s", text);
    } else {
        Logger::log(Logger::Info, "Mem", "internal RAM %s", text);
    }
}

void logChange(const char *tag, const char *what, const Snapshot &before, const Snapshot &after) {
    Logger::log(Logger::Info, tag, "%s: int free %lu->%lu largest %lu->%lu", what,
                static_cast<unsigned long>(before.free), static_cast<unsigned long>(after.free),
                static_cast<unsigned long>(before.largest), static_cast<unsigned long>(after.largest));
}

#endif

}  // namespace InternalRam
