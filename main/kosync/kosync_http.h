/* SPDX-License-Identifier: Apache-2.0
 * Blocking HTTP transport for the KOSync client (vi profile). Device: esp_http_client + the firmware TLS bundle
 * (kosync_http_esp.c). Mac simulator: libcurl (tools/simulator/src/kosync_http_host.c). Wi-Fi is brought up with
 * opds_net_up() (main/opds/opds_http.h) by the caller. No redirects are followed. TLS peers are verified.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>

typedef struct { const char *name, *value; } kosync_header_t;
typedef struct {
    const char *method;                 ///< "GET" | "PUT"
    const char *url;
    const kosync_header_t *headers;
    size_t header_count;
    const char *body;                   ///< NULL for GET
    size_t body_len;
    char *resp;                         ///< response body is copied here, truncated to resp_cap - 1, NUL terminated
    size_t resp_cap;
    size_t resp_len;
} kosync_req_t;

/// HTTP status code, or 0 on a connection/TLS failure.
int kosync_http_do(kosync_req_t *req);

/// True when Wi-Fi is already connected right now (device: the transfer service is in STA with a network).
/// Never starts anything; used to decide whether a fire-and-forget push on close/sleep may run at all.
bool kosync_net_ready_now(void);
