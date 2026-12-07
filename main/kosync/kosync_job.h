/* SPDX-License-Identifier: Apache-2.0
 * KOSync background job (vi profile): "check login" (wave 6a) and pull / push progress (wave 6b) on one FreeRTOS
 * task (Wi-Fi up, one or two calls, Wi-Fi down). The UI polls kosync_job_status() on its own thread.
 */
#pragma once
#include <stdbool.h>
#include "esp_err.h"
#include "kosync.h"
#include "kosync_client.h"

typedef enum { KOSYNC_JOB_IDLE, KOSYNC_JOB_BUSY, KOSYNC_JOB_DONE, KOSYNC_JOB_FAILED, KOSYNC_JOB_CANCELLED } kosync_job_phase_t;
typedef struct { kosync_job_phase_t phase; char message[112]; unsigned revision; } kosync_job_status_t;
typedef enum { KOSYNC_JOB_NONE, KOSYNC_JOB_CHECK, KOSYNC_JOB_PULL, KOSYNC_JOB_PUSH } kosync_job_kind_t;
/// Outcome of the last pull/push (read after the status turned DONE/FAILED).
typedef struct {
    kosync_job_kind_t kind;
    kosync_err_t err;
    bool have_remote;            ///< pull: the server had progress for this document
    kosync_progress_t remote;    ///< pull: that progress
} kosync_job_result_t;

/// Copies `cfg` (wiped when the job ends) and starts the check. ESP_ERR_INVALID_STATE while another job runs.
esp_err_t kosync_job_check_login(const kosync_cfg_t *cfg);
/// GET the progress of `doc`. `wifi_wait_ms` bounds the Wi-Fi bring-up (0 = the transport's own 30 s).
esp_err_t kosync_job_pull(const kosync_cfg_t *cfg, const char *doc, unsigned wifi_wait_ms);
/// PUT `progress`. `only_if_wifi_up`: do nothing (job ends quietly, never turns Wi-Fi on) unless the network is
/// already up: used when closing a book or going to sleep.
esp_err_t kosync_job_push(const kosync_cfg_t *cfg, const char *doc, const kosync_progress_t *progress, bool only_if_wifi_up);
void kosync_job_status(kosync_job_status_t *out);
void kosync_job_result(kosync_job_result_t *out);
void kosync_job_cancel_join(void);
/// Back to IDLE after the UI consumed a final state.
void kosync_job_ack(void);
/// True from the start until the task has fully ended (Wi-Fi released); a final status may be visible before that.
bool kosync_job_active(void);
/// Ask the running job to stop without waiting for it (closing a book must never block).
void kosync_job_cancel(void);
