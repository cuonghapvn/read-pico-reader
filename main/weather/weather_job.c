/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 19: see weather_job.h. Bounded: Wi-Fi bring-up 30 s (opds_net_up), HTTP 15 s, response <= 12 KB. */
#include "weather_job.h"
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "kosync_http.h"
#include "opds_http.h"

#define RESP_CAP 12288
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static wx_job_status_t s_status;
static atomic_bool s_running, s_cancel;
static bool s_geocode;
static char s_url[400], s_name[WX_NAME_MAX];
static int32_t s_lat, s_lon;
static wx_data_t s_forecast;
static wx_place_t s_places[WX_PLACES_MAX];
static int s_place_n;

static bool cancelled(void) { return atomic_load(&s_cancel); }
static void publish(wx_job_phase_t phase, const char *message) {
    portENTER_CRITICAL(&s_lock);
    s_status.phase = phase;
    if (message) snprintf(s_status.message, sizeof(s_status.message), "%s", message);
    ++s_status.revision;
    portEXIT_CRITICAL(&s_lock);
}
static void fetch(void) {
    char *resp = malloc(RESP_CAP);
    if (!resp) { publish(WX_JOB_FAILED, "Không đủ bộ nhớ"); return; }
    kosync_header_t hdr[] = {{"Accept", "application/json"}};
    kosync_req_t req = {.method = "GET", .url = s_url, .headers = hdr, .header_count = 1, .resp = resp, .resp_cap = RESP_CAP};
    int http = kosync_http_do(&req);
    char text[112];
    if (cancelled()) { free(resp); return; }
    if (http == 0) publish(WX_JOB_FAILED, "Không kết nối được tới Open-Meteo");
    else if (http == 429) publish(WX_JOB_FAILED, "Open-Meteo đang giới hạn tần suất, thử lại sau");
    else if (http != 200) { snprintf(text, sizeof(text), "Open-Meteo trả lỗi (%d)", http); publish(WX_JOB_FAILED, text); }
    else if (req.resp_len + 1 >= RESP_CAP) publish(WX_JOB_FAILED, "Dữ liệu trả về quá lớn");
    else if (s_geocode) {
        int n = wx_parse_geocode(resp, req.resp_len, s_places, WX_PLACES_MAX);
        portENTER_CRITICAL(&s_lock); s_place_n = n; portEXIT_CRITICAL(&s_lock);
        publish(WX_JOB_DONE, n ? "" : "Không tìm thấy thành phố nào");
    } else {
        wx_data_t d;
        if (wx_parse_forecast(resp, req.resp_len, &d)) {
            d.lat_e4 = s_lat; d.lon_e4 = s_lon;
            snprintf(d.name, sizeof(d.name), "%s", s_name);
            portENTER_CRITICAL(&s_lock); s_forecast = d; portEXIT_CRITICAL(&s_lock);
            publish(WX_JOB_DONE, "");
        } else publish(WX_JOB_FAILED, "Không đọc được dữ liệu thời tiết");
    }
    free(resp);
}
static void worker(void *arg) {
    (void)arg;
    const char *message = NULL;
    if (opds_net_up(cancelled, &message) != ESP_OK) { if (!cancelled()) publish(WX_JOB_FAILED, message); }
    else if (!cancelled()) fetch();
    opds_net_down();
    if (cancelled()) publish(WX_JOB_CANCELLED, "Đã hủy");
    atomic_store(&s_running, false);
    vTaskDelete(NULL);
}
static esp_err_t begin(bool geocode, const char *busy) {
    atomic_store(&s_cancel, false);
    portENTER_CRITICAL(&s_lock);
    unsigned revision = s_status.revision + 1;
    memset(&s_status, 0, sizeof(s_status));
    s_status.phase = WX_JOB_BUSY; s_status.revision = revision;
    snprintf(s_status.message, sizeof(s_status.message), "%s", busy);
    s_place_n = 0;
    portEXIT_CRITICAL(&s_lock);
    s_geocode = geocode;
    if (xTaskCreate(worker, "weather", 8192, NULL, 3, NULL) != pdPASS) {
        publish(WX_JOB_FAILED, "Không đủ bộ nhớ");
        atomic_store(&s_running, false);
        return ESP_FAIL;
    }
    return ESP_OK;
}
esp_err_t weather_job_forecast(const char *name, int32_t lat, int32_t lon) {
    if (atomic_exchange(&s_running, true)) return ESP_ERR_INVALID_STATE;
    s_lat = lat; s_lon = lon;
    snprintf(s_name, sizeof(s_name), "%s", name);
    if (!wx_forecast_url(s_url, sizeof(s_url), lat, lon)) { atomic_store(&s_running, false); return ESP_ERR_INVALID_ARG; }
    return begin(false, "Đang lấy thời tiết...");
}
esp_err_t weather_job_geocode(const char *query) {
    if (atomic_exchange(&s_running, true)) return ESP_ERR_INVALID_STATE;
    if (!wx_geocode_url(s_url, sizeof(s_url), query)) { atomic_store(&s_running, false); return ESP_ERR_INVALID_ARG; }
    return begin(true, "Đang tìm thành phố...");
}
void weather_job_status(wx_job_status_t *out) { portENTER_CRITICAL(&s_lock); *out = s_status; portEXIT_CRITICAL(&s_lock); }
bool weather_job_forecast_result(wx_data_t *out) { portENTER_CRITICAL(&s_lock); *out = s_forecast; portEXIT_CRITICAL(&s_lock); return true; }
int weather_job_places(wx_place_t *out, int max) {
    portENTER_CRITICAL(&s_lock);
    int n = s_place_n < max ? s_place_n : max;
    memcpy(out, s_places, (size_t)n * sizeof(*out));
    portEXIT_CRITICAL(&s_lock);
    return n;
}
void weather_job_cancel(void) { atomic_store(&s_cancel, true); }
void weather_job_ack(void) {
    if (atomic_load(&s_running)) return;
    portENTER_CRITICAL(&s_lock); s_status.phase = WX_JOB_IDLE; ++s_status.revision; portEXIT_CRITICAL(&s_lock);
}
bool weather_job_active(void) { return atomic_load(&s_running); }
