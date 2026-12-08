/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 24: see lock_extra.h. */
#include "lock_extra.h"
#include <string.h>

bool le_rect_hit(le_rect_t a, le_rect_t b) {
    return a.w > 0 && a.h > 0 && b.w > 0 && b.h > 0 && a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

/* ---- pinned-note frames ---- */
void le_note_geom(int frame, le_note_geom_t *g) {
    memset(g, 0, sizeof(*g));
    switch (frame) {
    case 1:     /* kẹp giấy: sheet with a shadow, a clip over the top edge on the left */
        g->paper = (le_rect_t){40, 130, 596, 1010};
        g->head = (le_rect_t){210, 160, 380, 44};
        g->body = (le_rect_t){84, 280, 508, 680};
        g->foot = (le_rect_t){84, 990, 508, 120};
        g->deco[g->ndeco++] = (le_rect_t){92, 56, 84, 200};          /* the clip */
        g->deco[g->ndeco++] = (le_rect_t){636, 142, 12, 1008};       /* shadow, right */
        g->deco[g->ndeco++] = (le_rect_t){52, 1140, 596, 12};        /* shadow, bottom */
        break;
    case 2:     /* sổ lò xo: spiral rings along the top edge */
        g->paper = (le_rect_t){40, 90, 604, 1036};
        g->head = (le_rect_t){84, 190, 516, 44};
        g->body = (le_rect_t){84, 268, 516, 692};
        g->foot = (le_rect_t){84, 990, 516, 120};
        g->deco[g->ndeco++] = (le_rect_t){40, 60, 604, 110};         /* ring row */
        g->deco[g->ndeco++] = (le_rect_t){58, 300, 6, 800};          /* margin rule, left of the text */
        break;
    case 3:     /* giấy nhớ: smaller sticky note, shadow, folded bottom-right corner */
        g->paper = (le_rect_t){50, 170, 584, 880};
        g->head = (le_rect_t){100, 262, 484, 44};
        g->body = (le_rect_t){100, 334, 484, 560};
        g->foot = (le_rect_t){100, 930, 420, 90};
        g->deco[g->ndeco++] = (le_rect_t){50, 170, 584, 56};         /* adhesive strip */
        g->deco[g->ndeco++] = (le_rect_t){544, 960, 90, 90};         /* fold */
        g->deco[g->ndeco++] = (le_rect_t){634, 184, 14, 876};        /* shadow, right */
        g->deco[g->ndeco++] = (le_rect_t){64, 1050, 584, 14};        /* shadow, bottom */
        break;
    default:    /* vé xé: torn zigzag top/bottom, notches and a perforation above the stub */
        g->paper = (le_rect_t){40, 90, 604, 1036};
        g->head = (le_rect_t){84, 142, 516, 44};
        g->body = (le_rect_t){84, 214, 516, 676};
        g->foot = (le_rect_t){84, 970, 516, 120};
        g->deco[g->ndeco++] = (le_rect_t){40, 90, 604, 30};          /* torn top */
        g->deco[g->ndeco++] = (le_rect_t){40, 1096, 604, 30};        /* torn bottom */
        g->deco[g->ndeco++] = (le_rect_t){40, 906, 604, 44};         /* notches + perforation */
    }
}

/* ---- Code 128 B ---- */
/* element widths bar,space,bar,space,bar,space per value 0..102, then start A/B/C (103..105); stop is separate */
static const char *const C128[107] = {
    "212222", "222122", "222221", "121223", "121322", "131222", "122213", "122312", "132212", "221213", "221312",
    "231212", "112232", "122132", "122231", "113222", "123122", "123221", "223211", "221132", "221231", "213212",
    "223112", "312131", "311222", "321122", "321221", "312212", "322112", "322211", "212123", "212321", "232121",
    "111323", "131123", "131321", "112313", "132113", "132311", "211313", "231113", "231311", "112133", "112331",
    "132131", "113123", "113321", "133121", "313121", "211331", "231131", "213113", "213311", "213131", "311123",
    "311321", "331121", "312113", "312311", "332111", "314111", "221411", "431111", "111224", "111422", "121124",
    "121421", "141122", "141221", "112214", "112412", "122114", "122411", "142112", "142211", "241211", "221114",
    "413111", "241112", "134111", "111242", "121142", "121241", "114212", "124112", "124211", "411212", "421112",
    "421211", "212141", "214121", "412121", "111143", "111341", "131141", "114113", "114311", "411113", "411311",
    "113141", "114131", "311141", "411131", "211412", "211214", "211232", "2331112"};
#define START_B 104
#define STOP 106

const char *le_c128_pattern(int value) { return value >= 0 && value <= STOP ? C128[value] : ""; }

bool le_c128_valid(const char *s) {
    if (!s || !*s) return false;
    size_t n = 0;
    for (; s[n]; ++n) if ((unsigned char)s[n] < 32 || (unsigned char)s[n] > 126) return false;
    return n <= LE_ID_MAX;
}
int le_c128_checksum(const char *s) {
    if (!le_c128_valid(s)) return -1;
    int sum = START_B;
    for (int i = 0; s[i]; ++i) sum += (s[i] - 32) * (i + 1);
    return sum % 103;
}
int le_c128_encode(const char *s, uint8_t *m, int cap) {
    const int chk = le_c128_checksum(s);
    if (chk < 0) return 0;
    int vals[LE_ID_MAX + 3], nv = 0;
    vals[nv++] = START_B;
    for (int i = 0; s[i]; ++i) vals[nv++] = s[i] - 32;
    vals[nv++] = chk;
    vals[nv++] = STOP;
    int n = 0;
    for (int v = 0; v < nv; ++v)
        for (const char *p = C128[vals[v]]; *p; ++p) {
            const int w = *p - '0';
            const bool bar = ((p - C128[vals[v]]) & 1) == 0;
            for (int k = 0; k < w; ++k) {
                if (n >= cap) return 0;
                m[n++] = bar ? 1 : 0;
            }
        }
    return n;
}

/* ---- avatar ---- */
bool le_avatar_scale(const uint8_t *gray, int sw, int sh, uint8_t *out) {
    if (!gray || !out || sw < 1 || sh < 1 || sw > 4096 || sh > 4096) return false;
    const int side = sw < sh ? sw : sh, ox = (sw - side) / 2, oy = (sh - side) / 2;
    for (int y = 0; y < LE_AV; ++y) {
        const int y0 = oy + (int)((int64_t)y * side / LE_AV);
        int y1 = oy + (int)((int64_t)(y + 1) * side / LE_AV);
        if (y1 <= y0) y1 = y0 + 1;
        for (int x = 0; x < LE_AV; ++x) {
            const int x0 = ox + (int)((int64_t)x * side / LE_AV);
            int x1 = ox + (int)((int64_t)(x + 1) * side / LE_AV);
            if (x1 <= x0) x1 = x0 + 1;
            uint32_t sum = 0;
            for (int yy = y0; yy < y1; ++yy)
                for (int xx = x0; xx < x1; ++xx) sum += gray[(size_t)yy * sw + xx];
            out[y * LE_AV + x] = (uint8_t)(sum / (uint32_t)((y1 - y0) * (x1 - x0)));
        }
    }
    return true;
}
void le_avatar_dither(const uint8_t *gray, uint8_t *packed, int *work) {
    int *cur = work + 1, *next = work + LE_AV + 3;       /* one spare cell each side */
    memset(work, 0, sizeof(int) * 2 * (LE_AV + 2));
    memset(packed, 0, LE_AV_BYTES);
    for (int y = 0; y < LE_AV; ++y) {
        for (int x = 0; x < LE_AV; ++x) {
            int v = gray[y * LE_AV + x] + cur[x] / 16;
            if (v < 0) v = 0;
            if (v > 255) v = 255;
            int lvl = (v + 42) / 85;                      /* nearest of 0, 85, 170, 255 */
            if (lvl > 3) lvl = 3;
            const int err = v - lvl * 85;
            cur[x + 1] += err * 7;
            next[x - 1] += err * 3;
            next[x] += err * 5;
            next[x + 1] += err * 1;
            const int i = y * LE_AV + x;
            packed[i >> 2] |= (uint8_t)(lvl << (6 - 2 * (i & 3)));
        }
        memcpy(cur - 1, next - 1, sizeof(int) * (LE_AV + 2));
        memset(next - 1, 0, sizeof(int) * (LE_AV + 2));
    }
}
int le_avatar_px(const uint8_t *packed, int x, int y) {
    const int i = y * LE_AV + x;
    return (packed[i >> 2] >> (6 - 2 * (i & 3))) & 3;
}
uint8_t le_avatar_gray(int level) { return (uint8_t)((level & 3) * 85); }

#define AV_MAGIC UINT32_C(0x3156414C)   /* "LAV1" */
static uint32_t fnv(const uint8_t *b, size_t n) {
    uint32_t h = 2166136261u;
    while (n--) h = (h ^ *b++) * 16777619u;
    return h;
}
size_t le_avatar_encode(const uint8_t *packed, uint8_t *out, size_t cap) {
    if (cap < LE_AV_FILE) return 0;
    const uint32_t m = AV_MAGIC, dims = (uint32_t)LE_AV | ((uint32_t)LE_AV << 16);
    memset(out, 0, 16);
    memcpy(out, &m, 4);
    memcpy(out + 4, &dims, 4);
    memcpy(out + 16, packed, LE_AV_BYTES);
    const uint32_t c = fnv(out, 16 + LE_AV_BYTES);
    memcpy(out + 16 + LE_AV_BYTES, &c, 4);
    return LE_AV_FILE;
}
bool le_avatar_decode(const uint8_t *in, size_t len, uint8_t *packed) {
    if (len != LE_AV_FILE) return false;
    uint32_t m, dims, c;
    memcpy(&m, in, 4);
    memcpy(&dims, in + 4, 4);
    memcpy(&c, in + 16 + LE_AV_BYTES, 4);
    if (m != AV_MAGIC || dims != ((uint32_t)LE_AV | ((uint32_t)LE_AV << 16)) || c != fnv(in, 16 + LE_AV_BYTES)) return false;
    memcpy(packed, in + 16, LE_AV_BYTES);
    return true;
}
