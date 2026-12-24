// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <unity.h>
#include <ArduinoJson.h>
#include <algorithm>
#include <map>
#include <utility>
#include <vector>

#include "ArduinoMock.h"
#include "web/WebContext.h"

// A WebRequest that records the response, for handler tests.
// Same shape as the fake in test_web_ota_handlers.
class FakeWebRequest final : public WebRequest {
public:
    std::map<String, String> args;
    std::vector<std::pair<String, String>> headers;
    WebUpload current_upload;
    size_t received = 0;
    bool connected = true;
    bool rejected = false;
    bool stopped = false;
    uint32_t upload_deadline_ms = 0;
    size_t pending_body = 0;
    size_t drained = 0;
    size_t drain_limit = 0;
    uint32_t drain_timeout = 0;
    int response_status = 0;
    String response_type;
    String response;

    bool hasArg(const char *name) const override { return args.count(name) != 0; }
    String arg(const char *name) const override {
        const auto found = args.find(name);
        return found == args.end() ? "" : found->second;
    }
    String uri() const override { return "/api/ota"; }
    void sendHeader(const char *name, const String &value, bool = false) override {
        headers.emplace_back(name, value);
    }
    void send(int status, const char *type, const String &content) override {
        response_status = status;
        response_type = type;
        response = content;
    }
    void send(int status, const char *type, const char *content) override {
        send(status, type, String(content));
    }
    bool clientConnected() const override { return connected; }
    void setUploadDeadlineMs(uint32_t timeout_ms) override { upload_deadline_ms = timeout_ms; }
    void clearUploadDeadline() override { upload_deadline_ms = 0; }
    void rejectUpload() override { rejected = true; }
    bool uploadRejected() const override { return rejected; }
    size_t pendingRequestBodyBytes() const override { return pending_body; }
    size_t drainPendingRequestBody(size_t max_bytes, uint32_t max_time_ms) override {
        drain_limit = max_bytes;
        drain_timeout = max_time_ms;
        const size_t amount = std::min(pending_body, max_bytes);
        pending_body -= amount;
        drained += amount;
        return amount;
    }
    void stopClient() override { stopped = true; connected = false; }
    bool beginStreamResponse(int, const char *, size_t, bool = false) override { return false; }
    int32_t writeStreamChunk(const uint8_t *, size_t, int &error) override {
        error = 0;
        return -1;
    }
    bool waitUntilWritable(uint16_t, int &error) override { error = 0; return false; }
    void endStreamResponse() override {}
    WebUpload upload() override { return current_upload; }

    ArduinoJson::JsonDocument json() const {
        ArduinoJson::JsonDocument document;
        const auto error = deserializeJson(document, response);
        TEST_ASSERT_FALSE_MESSAGE(error, response.c_str());
        return document;
    }

    String header(const char *name) const {
        for (const auto &entry : headers) {
            if (entry.first == name) {
                return entry.second;
            }
        }
        return "";
    }
};
