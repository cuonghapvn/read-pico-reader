/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 24: see lock_avatar.h. */
#include "lock_avatar.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include "book_cover.h"

#define CACHE LOCK_AVATAR_DIR "/avatar.bin"
#define DECODE_MAX 400            /* longest side of the decoded picture; the square crop is scaled down from it */

bool lock_avatar_load(uint8_t *packed) {
    FILE *f = fopen(CACHE, "rb");
    if (!f) return false;
    uint8_t *buf = malloc(LE_AV_FILE + 1);
    bool ok = false;
    if (buf) {
        const size_t n = fread(buf, 1, LE_AV_FILE + 1, f);
        ok = le_avatar_decode(buf, n, packed);
        free(buf);
    }
    fclose(f);
    return ok;
}

static bool save(const uint8_t *packed) {
    uint8_t *buf = malloc(LE_AV_FILE);
    if (!buf) return false;
    bool ok = le_avatar_encode(packed, buf, LE_AV_FILE) == LE_AV_FILE;
    mkdir("/sdcard/.readpico", 0775);
    mkdir(LOCK_AVATAR_DIR, 0775);
    const char *tmp = CACHE ".tmp";
    FILE *f = ok ? fopen(tmp, "wb") : NULL;
    ok = f && fwrite(buf, 1, LE_AV_FILE, f) == LE_AV_FILE;
    if (f && fclose(f) != 0) ok = false;
    free(buf);
    if (ok) { remove(CACHE); ok = rename(tmp, CACHE) == 0; }   /* FAT cannot rename over an existing file */
    if (!ok) remove(tmp);
    return ok;
}

lock_av_result_t lock_avatar_import(void) {
    static const char *const NAMES[] = {"avatar.png", "avatar.jpg", "avatar.jpeg", "avatar.webp"};
    char path[96];
    struct stat st;
    bool found = false, png = false;
    for (unsigned i = 0; i < sizeof(NAMES) / sizeof(NAMES[0]) && !found; ++i) {
        snprintf(path, sizeof(path), "%s/%s", LOCK_AVATAR_DIR, NAMES[i]);
        found = stat(path, &st) == 0 && S_ISREG(st.st_mode);
        png = i == 0;
    }
    if (!found) return LOCK_AV_NO_FILE;
    unsigned w = 0, h = 0;
    if (!book_image_file_dimensions(path, png, &w, &h) || !w || !h) return LOCK_AV_BAD_IMAGE;
    unsigned dw = w, dh = h;
    if (w > DECODE_MAX || h > DECODE_MAX) {                         /* keep the aspect, longest side DECODE_MAX */
        if (w >= h) { dw = DECODE_MAX; dh = (unsigned)((uint64_t)h * DECODE_MAX / w); }
        else { dh = DECODE_MAX; dw = (unsigned)((uint64_t)w * DECODE_MAX / h); }
        if (!dw) dw = 1;
        if (!dh) dh = 1;
    }
    uint8_t *gray = malloc((size_t)dw * dh), *sq = malloc(LE_AV * LE_AV), *packed = malloc(LE_AV_BYTES);
    int *work = malloc(sizeof(int) * 2 * (LE_AV + 2));
    lock_av_result_t r = LOCK_AV_NO_MEM;
    if (gray && sq && packed && work) {
        if (!book_image_file_grayscale(path, png, dw, dh, gray) || !le_avatar_scale(gray, (int)dw, (int)dh, sq)) r = LOCK_AV_BAD_IMAGE;
        else {
            le_avatar_dither(sq, packed, work);
            r = save(packed) ? LOCK_AV_OK : LOCK_AV_SAVE;
        }
    }
    free(gray); free(sq); free(packed); free(work);
    return r;
}

void lock_avatar_remove(void) { remove(CACHE); }
