/* SPDX-License-Identifier: Apache-2.0
 * KOSync background job (vi profile waves 6a/6b); same shape as opds_client.c (one task, status under a spinlock).
 */
#include "kosync_job.h"
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "kosync_client.h"
#include "kosync_http.h"
#include "kosync_store.h"
#include "opds_http.h"

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static kosync_job_status_t s_status;
static kosync_job_result_t s_result;
static atomic_bool s_running, s_cancel;
static kosync_cfg_t s_cfg;
static kosync_job_kind_t s_kind;
static char s_doc[33];
static kosync_progress_t s_progress;
static bool s_only_if_up;
static int64_t s_deadline_us;   ///< 0 = none; the Wi-Fi bring-up gives up after this

static bool cancelled(void) {
    return atomic_load(&s_cancel) || (s_deadline_us && esp_timer_get_time() > s_deadline_us);
}
static void publish(kosync_job_phase_t phase, const char *message) {
    portENTER_CRITICAL(&s_lock);
    s_status.phase = phase;
    if (message) snprintf(s_status.message, sizeof(s_status.message), "%s", message);
    ++s_status.revision;
    portEXIT_CRITICAL(&s_lock);
}
static void finish(kosync_err_t e, int http, bool have_remote, const kosync_progress_t *remote) {
    char text[112];
    if (e == KOSYNC_SERVER && http > 0) snprintf(text, sizeof(text), "%s (%d)", kosync_err_text(e), http);
    else snprintf(text, sizeof(text), "%s", kosync_err_text(e));
    portENTER_CRITICAL(&s_lock);
    s_result.kind = s_kind; s_result.err = e; s_result.have_remote = have_remote;
    if (remote) s_result.remote = *remote; else memset(&s_result.remote, 0, sizeof(s_result.remote));
    portEXIT_CRITICAL(&s_lock);
    publish(e == KOSYNC_OK ? KOSYNC_JOB_DONE : KOSYNC_JOB_FAILED, text);
}
static void worker(void *arg) {
    (void)arg;
    const char *message = NULL;
    bool skip_quiet = s_kind == KOSYNC_JOB_PUSH && s_only_if_up && !kosync_net_ready_now();
    if (skip_quiet) publish(KOSYNC_JOB_IDLE, "");     /* no Wi-Fi: nothing to do, nothing to show */
    else if (!cancelled() && opds_net_up(cancelled, &message) != ESP_OK) { if (!atomic_load(&s_cancel)) publish(KOSYNC_JOB_FAILED, message); }
    else if (!cancelled()) {
        int http = 0;
        s_deadline_us = 0;
        if (s_kind == KOSYNC_JOB_CHECK) finish(kosync_auth(&s_cfg, &http), http, false, NULL);
        else if (s_kind == KOSYNC_JOB_PULL) {
            kosync_progress_t remote;
            memset(&remote, 0, sizeof(remote));
            kosync_err_t e = kosync_get_progress(&s_cfg, s_doc, &remote);
            if (e == KOSYNC_NOT_FOUND) finish(KOSYNC_OK, 0, false, NULL);
            else finish(e, 0, e == KOSYNC_OK, &remote);
        } else finish(kosync_put_progress(&s_cfg, s_doc, &s_progress), 0, false, NULL);
    }
    opds_net_down();
    if (atomic_load(&s_cancel)) publish(KOSYNC_JOB_CANCELLED, "Đã hủy");
    kosync_cfg_wipe(&s_cfg);
    s_deadline_us = 0;
    atomic_store(&s_running, false);
    vTaskDelete(NULL);
}
static esp_err_t begin(kosync_job_kind_t kind, const kosync_cfg_t *cfg, const char *doc, const kosync_progress_t *progress,
                       bool only_if_up, unsigned wifi_wait_ms, const char *busy_text) {
    if (atomic_exchange(&s_running, true)) return ESP_ERR_INVALID_STATE;
    atomic_store(&s_cancel, false);
    s_cfg = *cfg; s_kind = kind; s_only_if_up = only_if_up;
    s_doc[0] = 0;
    if (doc) snprintf(s_doc, sizeof(s_doc), "%s", doc);
    if (progress) s_progress = *progress; else memset(&s_progress, 0, sizeof(s_progress));
    s_deadline_us = wifi_wait_ms ? esp_timer_get_time() + (int64_t)wifi_wait_ms * 1000 : 0;
    portENTER_CRITICAL(&s_lock);
    unsigned revision = s_status.revision + 1;
    memset(&s_status, 0, sizeof(s_status));
    memset(&s_result, 0, sizeof(s_result));
    s_status.phase = KOSYNC_JOB_BUSY; s_status.revision = revision;
    snprintf(s_status.message, sizeof(s_status.message), "%s", busy_text);
    portEXIT_CRITICAL(&s_lock);
    const char *refuse = kosync_cfg_check(&s_cfg);
    if (!refuse && !kosync_url_key_allowed(s_cfg.server)) refuse = kosync_err_text(KOSYNC_URL_REFUSED);
    if (!refuse && kind != KOSYNC_JOB_CHECK && !kosync_doc_id_valid(s_doc)) refuse = "Không đọc được sách để lấy mã tài liệu";
    if (!refuse && xTaskCreate(worker, "kosync", 8192, NULL, 3, NULL) != pdPASS) refuse = "Không đủ bộ nhớ";
    if (refuse) {
        kosync_cfg_wipe(&s_cfg);
        portENTER_CRITICAL(&s_lock);
        s_result.kind = kind;
        s_result.err = kosync_cfg_has_account(cfg) ? KOSYNC_BAD_ARG : KOSYNC_NO_ACCOUNT;
        portEXIT_CRITICAL(&s_lock);
        publish(KOSYNC_JOB_FAILED, refuse);
        atomic_store(&s_running, false);
        return ESP_FAIL;
    }
    return ESP_OK;
}
esp_err_t kosync_job_check_login(const kosync_cfg_t *cfg) {
    return begin(KOSYNC_JOB_CHECK, cfg, NULL, NULL, false, 0, "Đang kiểm tra đăng nhập...");
}
esp_err_t kosync_job_pull(const kosync_cfg_t *cfg, const char *doc, unsigned wifi_wait_ms) {
    return begin(KOSYNC_JOB_PULL, cfg, doc, NULL, false, wifi_wait_ms, "Đang đồng bộ tiến độ...");
}
esp_err_t kosync_job_push(const kosync_cfg_t *cfg, const char *doc, const kosync_progress_t *progress, bool only_if_wifi_up) {
    return begin(KOSYNC_JOB_PUSH, cfg, doc, progress, only_if_wifi_up, 0, "Đang gửi tiến độ...");
}
void kosync_job_status(kosync_job_status_t *out) { portENTER_CRITICAL(&s_lock); *out = s_status; portEXIT_CRITICAL(&s_lock); }
void kosync_job_result(kosync_job_result_t *out) { portENTER_CRITICAL(&s_lock); *out = s_result; portEXIT_CRITICAL(&s_lock); }
void kosync_job_cancel_join(void) {
    atomic_store(&s_cancel, true);
    for (int i = 0; atomic_load(&s_running) && i < 3000; ++i) vTaskDelay(pdMS_TO_TICKS(10));
}
void kosync_job_ack(void) {
    if (atomic_load(&s_running)) return;
    portENTER_CRITICAL(&s_lock); s_status.phase = KOSYNC_JOB_IDLE; ++s_status.revision; portEXIT_CRITICAL(&s_lock);
}
bool kosync_job_active(void) { return atomic_load(&s_running); }
void kosync_job_cancel(void) { atomic_store(&s_cancel, true); }
