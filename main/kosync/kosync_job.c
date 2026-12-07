/* SPDX-License-Identifier: Apache-2.0
 * KOSync background job (vi profile wave 6a); same shape as opds_client.c (one task, status under a spinlock).
 */
#include "kosync_job.h"
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "kosync_client.h"
#include "kosync_store.h"
#include "opds_http.h"

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static kosync_job_status_t s_status;
static atomic_bool s_running, s_cancel;
static kosync_cfg_t s_cfg;

static bool cancelled(void) { return atomic_load(&s_cancel); }
static void publish(kosync_job_phase_t phase, const char *message) {
    portENTER_CRITICAL(&s_lock);
    s_status.phase = phase;
    if (message) snprintf(s_status.message, sizeof(s_status.message), "%s", message);
    ++s_status.revision;
    portEXIT_CRITICAL(&s_lock);
}
static void worker(void *arg) {
    (void)arg;
    const char *message = NULL;
    if (!cancelled() && opds_net_up(cancelled, &message) != ESP_OK) { if (!cancelled()) publish(KOSYNC_JOB_FAILED, message); }
    else if (!cancelled()) {
        int http = 0;
        kosync_err_t e = kosync_auth(&s_cfg, &http);
        char text[112];
        if (e == KOSYNC_SERVER && http > 0) snprintf(text, sizeof(text), "%s (%d)", kosync_err_text(e), http);
        else snprintf(text, sizeof(text), "%s", kosync_err_text(e));
        publish(e == KOSYNC_OK ? KOSYNC_JOB_DONE : KOSYNC_JOB_FAILED, text);
    }
    opds_net_down();
    if (cancelled()) publish(KOSYNC_JOB_CANCELLED, "Đã hủy");
    kosync_cfg_wipe(&s_cfg);
    atomic_store(&s_running, false);
    vTaskDelete(NULL);
}
esp_err_t kosync_job_check_login(const kosync_cfg_t *cfg) {
    if (atomic_exchange(&s_running, true)) return ESP_ERR_INVALID_STATE;
    atomic_store(&s_cancel, false);
    s_cfg = *cfg;
    portENTER_CRITICAL(&s_lock);
    unsigned revision = s_status.revision + 1;
    memset(&s_status, 0, sizeof(s_status));
    s_status.phase = KOSYNC_JOB_BUSY; s_status.revision = revision;
    snprintf(s_status.message, sizeof(s_status.message), "Đang kiểm tra đăng nhập...");
    portEXIT_CRITICAL(&s_lock);
    const char *refuse = kosync_cfg_check(&s_cfg);
    if (!refuse && !kosync_url_key_allowed(s_cfg.server)) refuse = kosync_err_text(KOSYNC_URL_REFUSED);
    if (!refuse && xTaskCreate(worker, "kosync", 8192, NULL, 3, NULL) != pdPASS) refuse = "Không đủ bộ nhớ";
    if (refuse) {
        kosync_cfg_wipe(&s_cfg);
        publish(KOSYNC_JOB_FAILED, refuse);
        atomic_store(&s_running, false);
        return ESP_FAIL;
    }
    return ESP_OK;
}
void kosync_job_status(kosync_job_status_t *out) { portENTER_CRITICAL(&s_lock); *out = s_status; portEXIT_CRITICAL(&s_lock); }
void kosync_job_cancel_join(void) {
    atomic_store(&s_cancel, true);
    for (int i = 0; atomic_load(&s_running) && i < 3000; ++i) vTaskDelay(pdMS_TO_TICKS(10));
}
void kosync_job_ack(void) {
    if (atomic_load(&s_running)) return;
    portENTER_CRITICAL(&s_lock); s_status.phase = KOSYNC_JOB_IDLE; ++s_status.revision; portEXIT_CRITICAL(&s_lock);
}
