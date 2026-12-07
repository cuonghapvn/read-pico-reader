/* SPDX-License-Identifier: Apache-2.0
 * KOSync HTTP client (vi profile wave 6a): blocking calls over the transport in kosync_http.h. Pure C, host-tested
 * with a fake transport. Ported in part from CrossPoint Reader KOReaderSyncClient (MIT, Copyright (c) 2025
 * CrossPoint Reader organization; see LICENSE-CrossPoint.txt).
 * The account key goes out only where kosync_url_key_allowed() says so (https, or http to a private IPv4);
 * redirects are never followed, so the key cannot be bounced to another host.
 */
#pragma once
#include "kosync.h"

typedef enum {
    KOSYNC_OK, KOSYNC_NO_ACCOUNT, KOSYNC_URL_REFUSED, KOSYNC_NETWORK, KOSYNC_AUTH, KOSYNC_NOT_FOUND, KOSYNC_SERVER,
    KOSYNC_BAD_JSON, KOSYNC_BAD_ARG
} kosync_err_t;
/// Vietnamese text for the settings page.
const char *kosync_err_text(kosync_err_t e);
/// GET /users/auth. `http` (optional) receives the status code.
kosync_err_t kosync_auth(const kosync_cfg_t *cfg, int *http);
/// GET /syncs/progress/<doc>. 404, 204 and an empty object are NOT_FOUND (no remote progress yet).
kosync_err_t kosync_get_progress(const kosync_cfg_t *cfg, const char *doc, kosync_progress_t *out);
/// PUT /syncs/progress. `p->device` / `p->device_id` empty = the defaults (name "Metalio E-Ink", cfg device id).
kosync_err_t kosync_put_progress(const kosync_cfg_t *cfg, const char *doc, const kosync_progress_t *p);
