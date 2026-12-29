// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

#include "modules/WeatherTask.h"

#include <Arduino.h>
#include <atomic>
#include <esp_crt_bundle.h>
#include <errno.h>
#include <esp_err.h>
#include <esp_heap_caps.h>
#include <esp_http_client.h>
#include <esp_tls_errors.h>
#include <mbedtls/ssl.h>
#include <stdio.h>
#include <string.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <time.h>

#include "core/Logger.h"
#include "core/SocketCensus.h"

namespace WeatherTask {

namespace {

constexpr const char *kTag = "Weather";
// TLS handshakes need several KB of stack.
constexpr uint32_t kStackBytes = 10 * 1024;
constexpr UBaseType_t kPriority = 1;
constexpr int kTimeoutMs = 10000;

WeatherManager *g_manager = nullptr;
TaskHandle_t g_task = nullptr;
std::atomic<bool> g_time_trusted{false};
std::atomic<bool> g_wifi_connected{false};

void taskMain(void *) {
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        g_manager->check(millis(), time(nullptr), g_time_trusted.load(), g_wifi_connected.load());
    }
}

// mbedTLS 4 reports every allocation failure (SSL, X.509, bignum, PK) as
// PSA_ERROR_INSUFFICIENT_MEMORY, which ssl.h names MBEDTLS_ERR_SSL_ALLOC_FAILED.
bool isMbedtlsAllocFailure(int code) { return code == MBEDTLS_ERR_SSL_ALLOC_FAILED; }

// esp-tls's last error for a request that never got an HTTP status → Status.
WeatherApi::Status classifyTlsLayer(esp_err_t tls_err, int mbedtls_code) {
    switch (tls_err) {
        case ESP_ERR_ESP_TLS_CANNOT_RESOLVE_HOSTNAME: return WeatherApi::Status::DnsFailed;
        case ESP_ERR_ESP_TLS_CANNOT_CREATE_SOCKET:
        case ESP_ERR_ESP_TLS_UNSUPPORTED_PROTOCOL_FAMILY:
        case ESP_ERR_ESP_TLS_FAILED_CONNECT_TO_HOST:
        case ESP_ERR_ESP_TLS_SOCKET_SETOPT_FAILED: return WeatherApi::Status::ConnectFailed;
        case ESP_ERR_ESP_TLS_CONNECTION_TIMEOUT:
        case ESP_ERR_ESP_TLS_SERVER_HANDSHAKE_TIMEOUT: return WeatherApi::Status::Timeout;
        case ESP_ERR_ESP_TLS_TCP_CLOSED_FIN: return WeatherApi::Status::ConnectionLost;
        case ESP_ERR_NO_MEM: return WeatherApi::Status::NoMemory;
        default: break;
    }
    if (isMbedtlsAllocFailure(mbedtls_code)) return WeatherApi::Status::NoMemory;
    // Every other esp-tls code is an mbedTLS step (setup, handshake, certificate).
    return WeatherApi::Status::TlsFailed;
}

// "<step> <esp error>; tls <esp-tls error> <mbedTLS code> flags 0x<cert flags>;
// errno <n>; int RAM <free>/<largest>; sock <open>/<max>". Kept short so the whole log line fits
// Logger's 192-character message. Free internal RAM is included because the
// sockets, DNS and TLS handshake bookkeeping still use it (TLS buffers are in
// PSRAM, docs/MEMORY.md).
void describe(WeatherApi::Detail &detail, const char *step, esp_err_t err, esp_err_t tls_err, int mbedtls_code,
              int cert_flags, int sock_errno) {
    const unsigned free_internal =
        static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    const unsigned largest_internal =
        static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    const unsigned mbedtls_abs = static_cast<unsigned>(mbedtls_code < 0 ? -mbedtls_code : mbedtls_code);
    // Open sockets: with every lwIP slot taken no new connection can open.
    const SocketCensus::Count sockets = SocketCensus::take();
    snprintf(detail.text, sizeof(detail.text), "%s %s; tls %s %s0x%04X flags 0x%X; errno %d; int RAM %u/%u; sock %d/%d",
             step, esp_err_to_name(err), tls_err == ESP_OK ? "none" : esp_err_to_name(tls_err),
             mbedtls_code < 0 ? "-" : "", mbedtls_abs, static_cast<unsigned>(cert_flags), sock_errno, free_internal,
             largest_internal, sockets.open, sockets.total);
}

// Status + words for a request that failed at `step` without an HTTP status.
WeatherApi::Status transportFailure(esp_http_client_handle_t client, const char *step, esp_err_t err,
                                    WeatherApi::Detail &detail) {
    int tls_code = 0;
    int cert_flags = 0;
    const esp_err_t tls_err = esp_http_client_get_and_clear_last_tls_error(client, &tls_code, &cert_flags);
    // esp-tls stores mbedTLS's code negated (esp_tls_mbedtls.c captures -ret);
    // turn it back into mbedTLS's own negative form.
    const int mbedtls_code = tls_code > 0 ? -tls_code : tls_code;
    const int sock_errno = esp_http_client_get_errno(client);
    describe(detail, step, err, tls_err, mbedtls_code, cert_flags, sock_errno);
    if (err == ESP_ERR_NO_MEM) return WeatherApi::Status::NoMemory;
    if (err == ESP_ERR_HTTP_EAGAIN || sock_errno == EAGAIN || sock_errno == ETIMEDOUT) {
        return WeatherApi::Status::Timeout;
    }
    // ESP_ERR_INVALID_STATE: no esp-tls error handle to read (esp_tls_get_and_clear_last_error).
    if (tls_err == ESP_OK || tls_err == ESP_ERR_INVALID_STATE) {
        // esp-tls recorded nothing: on connect the HTTP client failed around it;
        // later, the connection was made and then dropped or answered nothing.
        return strcmp(step, "connect") == 0 ? WeatherApi::Status::ConnectFailed : WeatherApi::Status::ConnectionLost;
    }
    return classifyTlsLayer(tls_err, mbedtls_code);
}

}  // namespace

WeatherApi::Status httpGet(const char *url, int &http_status, char *body, size_t cap, size_t &len, bool &truncated,
                           WeatherApi::Detail &detail) {
    http_status = 0;
    len = 0;
    truncated = false;
    detail = WeatherApi::Detail{};
    if (!body || cap < 2) {
        // A caller bug, not a network fault: shown as a service error with this text.
        snprintf(detail.text, sizeof(detail.text), "response buffer too small (%u bytes)", static_cast<unsigned>(cap));
        return WeatherApi::Status::ServiceError;
    }
    body[0] = '\0';
    esp_http_client_config_t config = {};
    config.url = url;
    config.method = HTTP_METHOD_GET;
    config.timeout_ms = kTimeoutMs;
    config.crt_bundle_attach = esp_crt_bundle_attach;
    config.disable_auto_redirect = true;
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (!client) {
        describe(detail, "init", ESP_ERR_NO_MEM, ESP_OK, 0, 0, 0);
        return WeatherApi::Status::NoMemory;
    }
    WeatherApi::Status result = WeatherApi::Status::Ok;
    const esp_err_t open_err = esp_http_client_open(client, 0);
    if (open_err != ESP_OK) {
        result = transportFailure(client, "connect", open_err, detail);
    } else {
        const int64_t headers = esp_http_client_fetch_headers(client);
        if (headers < 0) {
            const esp_err_t err = headers == -ESP_ERR_HTTP_EAGAIN ? ESP_ERR_HTTP_EAGAIN : ESP_FAIL;
            result = transportFailure(client, "headers", err, detail);
        } else {
            http_status = esp_http_client_get_status_code(client);
            for (;;) {
                const int got = esp_http_client_read(client, body + len, static_cast<int>(cap - 1 - len));
                if (got < 0) {
                    // Connection broke mid-body: the status arrived, the answer did not.
                    result = transportFailure(client, "body", got == -ESP_ERR_HTTP_EAGAIN ? ESP_ERR_HTTP_EAGAIN
                                                                                          : ESP_FAIL,
                                              detail);
                    break;
                }
                if (got == 0) break;
                len += static_cast<size_t>(got);
                if (len >= cap - 1) {
                    char extra = 0;
                    truncated = esp_http_client_read(client, &extra, 1) > 0;
                    break;
                }
            }
        }
        esp_http_client_close(client);
    }
    esp_http_client_cleanup(client);
    body[len] = '\0';
    return result;
}

bool begin(WeatherManager &manager) {
    if (g_task) return true;
    g_manager = &manager;
    manager.setHttpGet(httpGet);
    if (xTaskCreate(taskMain, "weather", kStackBytes, nullptr, kPriority, &g_task) != pdPASS) {
        g_task = nullptr;
        LOGE(kTag, "weather task could not be created; outdoor temperature disabled");
        return false;
    }
    return true;
}

void kick(bool time_trusted, bool wifi_connected) {
    if (!g_task) return;
    g_time_trusted.store(time_trusted);
    g_wifi_connected.store(wifi_connected);
    xTaskNotifyGive(g_task);
}

}  // namespace WeatherTask
