/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 5a: TF card saves of the tools/games, see fun_store.h. */
#include "fun_store.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "fun_blob.h"

#define FUN_DIR "/sdcard/.readpico/fun"

static bool read_file(const char *path, uint32_t magic, uint16_t version, void *data, size_t len) {
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    size_t cap = len + FUN_BLOB_HEADER + 1;
    uint8_t *buf = malloc(cap);
    bool ok = false;
    if (buf) {
        size_t n = fread(buf, 1, cap, f);
        ok = fun_blob_unpack(magic, version, buf, n, data, len);
        free(buf);
    }
    fclose(f);
    return ok;
}

bool fun_store_load_in(const char *dir, const char *name, uint32_t magic, uint16_t version, void *data, size_t len) {
    char path[128];
    snprintf(path, sizeof(path), "%s/%s.bin", dir, name);
    if (read_file(path, magic, version, data, len)) return true;
    snprintf(path, sizeof(path), "%s/%s.bak", dir, name);
    return read_file(path, magic, version, data, len);
}

bool fun_store_load(const char *name, uint32_t magic, uint16_t version, void *data, size_t len) {
    return fun_store_load_in(FUN_DIR, name, magic, version, data, len);
}
bool fun_store_save(const char *name, uint32_t magic, uint16_t version, const void *data, size_t len) {
    return fun_store_save_in(FUN_DIR, name, magic, version, data, len);
}

bool fun_store_save_in(const char *dir, const char *name, uint32_t magic, uint16_t version, const void *data, size_t len) {
    char path[128], tmp[128], bak[128];
    snprintf(path, sizeof(path), "%s/%s.bin", dir, name);
    snprintf(tmp, sizeof(tmp), "%s/%s.tmp", dir, name);
    snprintf(bak, sizeof(bak), "%s/%s.bak", dir, name);
    mkdir("/sdcard/.readpico", 0775);          /* only the parent; a host test passes a temp dir that already exists */
    mkdir(dir, 0775);
    size_t cap = len + FUN_BLOB_HEADER;
    uint8_t *buf = malloc(cap);
    if (!buf) return false;
    size_t n = fun_blob_pack(magic, version, data, len, buf, cap);
    FILE *f = n ? fopen(tmp, "wb") : NULL;
    bool ok = f && fwrite(buf, 1, n, f) == n;
    free(buf);
    if (f && fflush(f) != 0) ok = false;
    if (f && fclose(f) != 0) ok = false;
    if (!ok) { remove(tmp); return false; }
    remove(bak);
    rename(path, bak);                         /* may fail on the first save: nothing to keep yet */
    if (rename(tmp, path) != 0) { rename(bak, path); remove(tmp); return false; }
    return true;
}
