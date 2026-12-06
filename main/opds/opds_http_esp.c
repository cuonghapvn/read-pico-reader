/* SPDX-License-Identifier: Apache-2.0
 * Device transport for the OPDS client (vi profile): esp_http_client with the firmware TLS bundle, saved Wi-Fi
 * brought up like the online-font worker (temporary STA + BLE network lease, restored afterwards).
 */
#include "opds_http.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "ble_page_turner.h"
#include "read_pico_transfer.h"

struct opds_http { esp_http_client_handle_t client; opds_http_head_t *head; };
static bool s_owned, s_lease;

esp_err_t opds_net_up(bool (*cancelled)(void), const char **message) {
    *message = "Không kết nối được Wi-Fi, hãy thử lại";
    esp_err_t err = ble_pt_network_acquire();
    if (err != ESP_OK) { *message = "Bluetooth đang bận, thử lại sau"; return err; }
    s_lease = true;
    read_pico_transfer_status_t st; read_pico_transfer_get_status(&st);
    if (!(st.mode == READ_PICO_TRANSFER_MODE_STA && st.network_ready && st.state != READ_PICO_TRANSFER_UPLOADING)) {
        if (st.state != READ_PICO_TRANSFER_STOPPED) { *message = "Wi-Fi đang dùng cho chuyển sách, hãy dừng trước"; return ESP_ERR_INVALID_STATE; }
        char name[33]; bool saved = false;
        if (read_pico_transfer_get_saved_wifi(name, &saved) != ESP_OK || !saved) { *message = "Chưa có Wi-Fi đã lưu: vào Tệp > Wi-Fi để kết nối trước"; return ESP_ERR_NOT_FOUND; }
        read_pico_transfer_cfg_t cfg = {.mode = READ_PICO_TRANSFER_MODE_STA, .network_only = true};
        if ((err = read_pico_transfer_start(&cfg)) != ESP_OK) return err;
        s_owned = true;
        for (int64_t limit = esp_timer_get_time() + 30000000; ; vTaskDelay(pdMS_TO_TICKS(100))) {
            if (cancelled() || esp_timer_get_time() > limit) return ESP_ERR_TIMEOUT;
            read_pico_transfer_service_poll(); read_pico_transfer_get_status(&st);
            if (st.network_ready) break;
            if (st.state == READ_PICO_TRANSFER_ERROR) return ESP_FAIL;
        }
    }
    /* TLS needs a real clock; the transfer service sets it right after connecting. */
    for (int64_t limit = esp_timer_get_time() + 10000000; time(NULL) < 1704067200; vTaskDelay(pdMS_TO_TICKS(200))) {
        if (cancelled() || esp_timer_get_time() > limit) { *message = "Chưa đồng bộ được giờ qua Wi-Fi, thử lại sau"; return ESP_ERR_INVALID_STATE; }
        read_pico_transfer_service_poll();
    }
    return ESP_OK;
}
void opds_net_down(void) {
    if (s_owned) read_pico_transfer_stop();
    if (s_lease) ble_pt_network_release();
    s_owned = s_lease = false;
}
static esp_err_t on_event(esp_http_client_event_t *ev) {
    opds_http_head_t *head = ev->user_data;
    if (!head || ev->event_id != HTTP_EVENT_ON_HEADER || !ev->header_key || !ev->header_value) return ESP_OK;
    size_t n = strlen(ev->header_value);
    if (!strcasecmp(ev->header_key, "Location")) { if (n < sizeof(head->location)) memcpy(head->location, ev->header_value, n + 1); }
    else if (!strcasecmp(ev->header_key, "Content-Type")) snprintf(head->type, sizeof(head->type), "%s", ev->header_value);
    return ESP_OK;
}
opds_http_t *opds_http_open(const char *url, const char *authorization, const char *accept, opds_http_head_t *head) {
    memset(head, 0, sizeof(*head)); head->length = -1;
    opds_http_t *h = calloc(1, sizeof(*h)); if (!h) return NULL;
    h->head = head;
    esp_http_client_config_t cfg = {.url = url, .timeout_ms = 15000, .buffer_size = 4096, .buffer_size_tx = 2048,
        .crt_bundle_attach = esp_crt_bundle_attach, .disable_auto_redirect = true, .event_handler = on_event, .user_data = head};
    h->client = esp_http_client_init(&cfg);
    if (!h->client) { free(h); return NULL; }
    esp_http_client_set_header(h->client, "User-Agent", "lab-eink-reader-opds/1");
    esp_http_client_set_header(h->client, "Accept-Encoding", "identity");
    if (accept) esp_http_client_set_header(h->client, "Accept", accept);
    if (authorization) esp_http_client_set_header(h->client, "Authorization", authorization);
    if (esp_http_client_open(h->client, 0) != ESP_OK || esp_http_client_fetch_headers(h->client) < 0) { opds_http_close(h); return NULL; }
    if (authorization) esp_http_client_delete_header(h->client, "Authorization");
    head->status = esp_http_client_get_status_code(h->client);
    int64_t length = esp_http_client_get_content_length(h->client);
    head->length = esp_http_client_is_chunked_response(h->client) || length <= 0 ? -1 : length;
    esp_http_client_set_user_data(h->client, NULL);
    return h;
}
int opds_http_read(opds_http_t *h, char *buf, int len, bool (*cancelled)(void)) {
    int64_t idle = esp_timer_get_time();
    while (!cancelled()) {
        int n = esp_http_client_read(h->client, buf, len);
        if (n > 0) return n;
        if (n == 0 && esp_http_client_is_complete_data_received(h->client)) return 0;
        if (n < 0 && n != -ESP_ERR_HTTP_EAGAIN) return -1;
        if (esp_timer_get_time() - idle > 20000000) return -1;
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    return -1;
}
void opds_http_close(opds_http_t *h) {
    if (!h) return;
    if (h->client) esp_http_client_cleanup(h->client);
    free(h);
}
