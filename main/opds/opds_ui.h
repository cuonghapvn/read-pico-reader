/* SPDX-License-Identifier: Apache-2.0
 * OPDS library page helpers (vi profile): bounded back stack, catalog form validation and size labels.
 * Pure C without UI, IO or heap (host-tested by tools/opds_ui_host_test.py); the page is main/apps/app_opds.c.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "opds.h"

/// Feed pages remembered for "back"; pushing onto a full stack drops the oldest page.
#define OPDS_BACK_DEPTH 8
typedef struct {
    char url[OPDS_BACK_DEPTH][OPDS_URL_MAX];
    unsigned count;
} opds_back_t;

void opds_back_clear(opds_back_t *b);
/// Empty or over-long URLs are ignored (returns false).
bool opds_back_push(opds_back_t *b, const char *url);
/// Copy the newest URL into `out` and remove it; false when empty or `cap` too small (stack unchanged then).
bool opds_back_pop(opds_back_t *b, char *out, size_t cap);

/// Strip leading/trailing ASCII spaces, tabs and line breaks in place.
void opds_trim(char *s);
/// Catalog form check on trimmed fields. NULL = valid, else a Vietnamese message for the form.
/// Rules: name required; URL http:// or https:// with a host, no spaces/control bytes, < `url_cap`;
/// a password needs a user; a user/password needs https://.
const char *opds_form_check(const char *name, const char *url, const char *user, const char *pass, size_t url_cap);
/// "340 KB", "1,2 MB" (Vietnamese decimal comma); 0 bytes = empty string (unknown size).
void opds_format_size(uint32_t bytes, char *out, size_t cap);
