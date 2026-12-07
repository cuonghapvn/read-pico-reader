/* SPDX-License-Identifier: Apache-2.0
 * KOSync background job (vi profile wave 6a): "check login" on a FreeRTOS task (Wi-Fi up, one auth call, Wi-Fi
 * down). The UI polls kosync_job_status() on its own thread. Wave 6b adds pull/push on the same worker.
 */
#pragma once
#include <stdbool.h>
#include "esp_err.h"
#include "kosync.h"

typedef enum { KOSYNC_JOB_IDLE, KOSYNC_JOB_BUSY, KOSYNC_JOB_DONE, KOSYNC_JOB_FAILED, KOSYNC_JOB_CANCELLED } kosync_job_phase_t;
typedef struct { kosync_job_phase_t phase; char message[112]; unsigned revision; } kosync_job_status_t;

/// Copies `cfg` (wiped when the job ends) and starts the check. ESP_ERR_INVALID_STATE while another job runs.
esp_err_t kosync_job_check_login(const kosync_cfg_t *cfg);
void kosync_job_status(kosync_job_status_t *out);
void kosync_job_cancel_join(void);
/// Back to IDLE after the UI consumed a final state.
void kosync_job_ack(void);
