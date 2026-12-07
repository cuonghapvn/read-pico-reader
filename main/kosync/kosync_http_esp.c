/* SPDX-License-Identifier: Apache-2.0
 * Device transport for the KOSync client (vi profile): esp_http_client with the firmware TLS bundle. The caller
 * has brought Wi-Fi up (opds_net_up). No redirects, 15 s timeout, response capped by the caller's buffer.
 */
#include "kosync_http.h"
#include <string.h>
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "read_pico_transfer.h"

int kosync_http_do(kosync_req_t *req) {
    esp_http_client_config_t cfg = {.url = req->url, .timeout_ms = 15000, .buffer_size = 2048, .buffer_size_tx = 1536,
        .crt_bundle_attach = esp_crt_bundle_attach, .disable_auto_redirect = true};
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    if (!c) return 0;
    int status = 0;
    esp_http_client_set_method(c, !strcmp(req->method, "PUT") ? HTTP_METHOD_PUT : HTTP_METHOD_GET);
    esp_http_client_set_header(c, "User-Agent", "lab-eink-reader-kosync/1");
    esp_http_client_set_header(c, "Accept-Encoding", "identity");
    for (size_t i = 0; i < req->header_count; ++i) esp_http_client_set_header(c, req->headers[i].name, req->headers[i].value);
    if (esp_http_client_open(c, (int)req->body_len) != ESP_OK) goto done;
    if (req->body_len && esp_http_client_write(c, req->body, (int)req->body_len) != (int)req->body_len) goto done;
    if (esp_http_client_fetch_headers(c) < 0) goto done;
    status = esp_http_client_get_status_code(c);
    req->resp_len = 0;
    for (;;) {
        char tmp[256];
        int n = esp_http_client_read(c, tmp, sizeof(tmp));
        if (n <= 0) break;
        size_t room = req->resp_cap > req->resp_len + 1 ? req->resp_cap - req->resp_len - 1 : 0;
        size_t take = (size_t)n < room ? (size_t)n : room;
        memcpy(req->resp + req->resp_len, tmp, take);
        req->resp_len += take;
    }
    if (req->resp_cap) req->resp[req->resp_len] = 0;
done:
    esp_http_client_cleanup(c);
    return status;
}
bool kosync_net_ready_now(void) {
    read_pico_transfer_status_t st;
    read_pico_transfer_get_status(&st);
    return st.mode == READ_PICO_TRANSFER_MODE_STA && st.network_ready && st.state != READ_PICO_TRANSFER_UPLOADING;
}
