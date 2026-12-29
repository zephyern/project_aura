// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// Buffers that belong in PSRAM, not the small internal RAM.
//
// With CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL=4096 (sdkconfig.defaults.idf61),
// every plain malloc/new of 4096 bytes or less comes from internal RAM, which
// Wi-Fi, lwIP's sockets and DNS also need. The long-history read buffers, the
// weather response and the chart JSON are all at or under that size and are
// made again on every load, so they took internal RAM in pieces and split it
// (docs/MEMORY.md). These helpers ask PSRAM first and use internal RAM only
// when PSRAM is full, as LVGL's allocator does (core/LvglMemory.cpp).
//
// Native tests have no PSRAM: there the helpers are plain malloc/free.

#include <stddef.h>
#include <stdlib.h>

#include <memory>

#if !defined(UNIT_TEST)
#include <esp_heap_caps.h>
#endif

namespace PsramAlloc {

inline void *alloc(size_t size) {
#if defined(UNIT_TEST)
    return malloc(size);
#else
    return heap_caps_malloc_prefer(size, 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
#endif
}

inline void *realloc(void *pointer, size_t size) {
#if defined(UNIT_TEST)
    return ::realloc(pointer, size);
#else
    return heap_caps_realloc_prefer(pointer, size, 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT,
                                    MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
#endif
}

inline void release(void *pointer) {
#if defined(UNIT_TEST)
    ::free(pointer);
#else
    heap_caps_free(pointer);
#endif
}

struct Release {
    void operator()(void *pointer) const { release(pointer); }
};

// An owned array of `count` T in PSRAM; empty (null) when there is no memory.
// For plain bytes and trivially constructible types only: nothing is constructed.
template <typename T>
using Array = std::unique_ptr<T[], Release>;

template <typename T>
Array<T> array(size_t count) {
    return Array<T>(static_cast<T *>(alloc(count * sizeof(T))));
}

}  // namespace PsramAlloc
