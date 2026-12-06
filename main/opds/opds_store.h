/* SPDX-License-Identifier: Apache-2.0
 * OPDS catalog list (vi profile): name, URL, optional Basic-auth user/password typed on the device.
 * Stored as one blob in the S31 settings NVS namespace (cleared by factory reset). Never logged.
 */
#pragma once
#include <stdbool.h>
#include "esp_err.h"

#define OPDS_CATALOG_MAX 10
typedef struct {
    char name[48];
    char url[256];
    char user[64];
    char pass[64];
} opds_catalog_t;

/// Load the saved list; the presets when nothing was saved yet (or the blob is invalid). Returns the count.
unsigned opds_store_load(opds_catalog_t out[OPDS_CATALOG_MAX]);
/// Save the whole list (count <= OPDS_CATALOG_MAX).
esp_err_t opds_store_save(const opds_catalog_t *list, unsigned count);
/// Wipe a catalog copy (credentials) from RAM.
void opds_catalog_wipe(opds_catalog_t *c);
