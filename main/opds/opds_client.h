/* SPDX-License-Identifier: Apache-2.0
 * OPDS background worker (vi profile): one job at a time (feed page, search, or book download to the TF card).
 * The UI polls opds_client_status() and takes a finished page with opds_client_take_feed() on its own thread.
 * Credentials are sent only over https:// to the catalog's own host; never logged.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "opds.h"
#include "opds_store.h"

#define OPDS_DOWNLOAD_MAX (50u * 1024u * 1024u)
#define OPDS_FEED_MAX (4u * 1024u * 1024u)

typedef enum { OPDS_IDLE, OPDS_BUSY, OPDS_DONE, OPDS_FAILED, OPDS_NEED_AUTH, OPDS_CANCELLED } opds_phase_t;
typedef enum { OPDS_JOB_FEED, OPDS_JOB_SEARCH, OPDS_JOB_DOWNLOAD } opds_job_kind_t;

typedef struct {
    opds_phase_t phase;
    opds_job_kind_t job;
    uint32_t received, total;   ///< download progress (total 0 = unknown)
    char message[112];          ///< Vietnamese status or error
    char url[OPDS_URL_MAX];     ///< final URL of the fetched page (base for relative links)
    char path[288];             ///< saved book path after a download
    unsigned revision;
} opds_status_t;

/// Fetch one Atom feed page. `url` must be absolute.
esp_err_t opds_client_fetch(const opds_catalog_t *catalog, const char *url);
/// Search: `search` is the absolute rel=search href; a template when `is_template`, else an OpenSearch description.
esp_err_t opds_client_search(const opds_catalog_t *catalog, const char *search, bool is_template, const char *terms);
/// Download an acquisition link to the TF card books folder (sanitised unique name from `title`).
esp_err_t opds_client_download(const opds_catalog_t *catalog, const char *url, const char *title, opds_acq_t type, uint32_t length);
void opds_client_status(opds_status_t *out);
/// UI thread: after DONE of a feed/search job, make the new page current and return it (stays valid until the next take).
const opds_feed_t *opds_client_take_feed(void);
/// Current page (NULL before the first successful fetch).
const opds_feed_t *opds_client_feed(void);
/// Request cancel and wait for the worker to stop.
void opds_client_cancel_join(void);
/// Reset to IDLE (after the UI consumed a final state).
void opds_client_ack(void);
