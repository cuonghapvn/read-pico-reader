/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 19: weather network job. One FreeRTOS task (same shape as kosync_job.c): Wi-Fi up (only started by a user
 * tap), one HTTPS GET to Open-Meteo through kosync_http_do, Wi-Fi down, parse with weather.c. The UI polls the status.
 */
#pragma once
#include <stdbool.h>
#include "esp_err.h"
#include "weather.h"

typedef enum { WX_JOB_IDLE, WX_JOB_BUSY, WX_JOB_DONE, WX_JOB_FAILED, WX_JOB_CANCELLED } wx_job_phase_t;
typedef struct { wx_job_phase_t phase; char message[112]; unsigned revision; } wx_job_status_t;

esp_err_t weather_job_forecast(const char *name, int32_t lat_e4, int32_t lon_e4);
esp_err_t weather_job_geocode(const char *query);
void weather_job_status(wx_job_status_t *out);
/// After DONE: the parsed forecast (fetched_utc not set: caller stamps it) / the found places (count returned).
bool weather_job_forecast_result(wx_data_t *out);
int weather_job_places(wx_place_t *out, int max);
void weather_job_cancel(void);     /* non-blocking; the task releases Wi-Fi by itself */
void weather_job_ack(void);        /* back to IDLE after a final state was shown */
bool weather_job_active(void);
