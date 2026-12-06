/* SPDX-License-Identifier: Apache-2.0
 * Minimal blocking HTTP transport for the OPDS client (vi profile). Device: esp_http_client + the firmware's
 * TLS certificate bundle (opds_http_esp.c). Mac simulator: libcurl (tools/simulator/src/opds_http_host.c).
 * No automatic redirects: the client follows Location itself so it can drop credentials on scheme/host changes.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "opds.h"

typedef struct opds_http opds_http_t;
typedef struct {
    int status;
    int64_t length;              ///< Content-Length, -1 when unknown
    char location[OPDS_URL_MAX]; ///< Location header (empty when absent or too long)
    char type[80];               ///< Content-Type
} opds_http_head_t;

/// Bring the network up (device: saved Wi-Fi in STA mode, clock set for TLS). `cancelled` is polled.
esp_err_t opds_net_up(bool (*cancelled)(void), const char **message);
void opds_net_down(void);
/// GET `url`; `authorization` is a full header value ("Basic ...") or NULL. NULL return = connection/TLS failure.
opds_http_t *opds_http_open(const char *url, const char *authorization, const char *accept, opds_http_head_t *head);
/// >0 bytes read, 0 = complete, <0 = error/stall (20 s) or `cancelled`.
int opds_http_read(opds_http_t *h, char *buf, int len, bool (*cancelled)(void));
void opds_http_close(opds_http_t *h);
