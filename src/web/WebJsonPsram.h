// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// Chart JSON for the web dashboard, built and sent from PSRAM.
//
// ArduinoJson grows a document in 1 KB pools and Arduino's String grows by
// realloc; both are plain malloc, so with SPIRAM_MALLOC_ALWAYSINTERNAL=4096
// every pool and every small String step came from internal RAM. A 24-hour
// /api/charts reply holds thousands of values, so one request took tens of
// KB of internal RAM in 1 KB pieces while Wi-Fi and DNS needed it too
// (docs/MEMORY.md). Here the document's pools and the reply text both live in
// PSRAM (core/PsramAlloc.h).

#include <ArduinoJson.h>

#include "core/PsramAlloc.h"
#include "web/WebResponseUtils.h"

namespace WebJsonPsram {

class Allocator : public ArduinoJson::Allocator {
public:
    void *allocate(size_t size) override { return PsramAlloc::alloc(size); }
    void deallocate(void *pointer) override { PsramAlloc::release(pointer); }
    void *reallocate(void *pointer, size_t size) override { return PsramAlloc::realloc(pointer, size); }
};

// The one allocator every chart document shares; it holds no state.
inline Allocator &allocator() {
    static Allocator instance;
    return instance;
}

// Serializes `doc` into one PSRAM buffer and sends it with the no-store
// headers. Out of memory: a short 503 reply instead of a cut-off body.
template <typename Server>
void send(Server &server, int status_code, ArduinoJson::JsonDocument &doc) {
    const size_t length = measureJson(doc);
    PsramAlloc::Array<char> text = PsramAlloc::array<char>(length + 1);
    WebResponseUtils::sendNoStoreHeaders(server);
    if (!text) {
        server.send(503, "application/json", "{\"success\":false,\"error\":\"Out of memory\"}");
        return;
    }
    serializeJson(doc, text.get(), length + 1);
    server.send(status_code, "application/json", text.get());
}

}  // namespace WebJsonPsram
