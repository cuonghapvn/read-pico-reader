/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 5a: Minesweeper, see minesweeper.h. */
#include "minesweeper.h"
#include <string.h>
#include "fun_blob.h"

bool ms_new(ms_t *m, int w, int h, int mines, uint32_t seed) {
    if (w < 5 || h < 5 || w > MS_MAX_SIDE || h > MS_MAX_SIDE || mines < 1 || mines > w * h - 9) return false;
    memset(m, 0, sizeof(*m));
    m->w = (uint8_t)w; m->h = (uint8_t)h; m->mines = (uint8_t)mines; m->seed = seed ? seed : 1u; m->boom = -1;
    return true;
}
bool ms_valid(ms_t *m) {
    if (m->w < 5 || m->h < 5 || m->w > MS_MAX_SIDE || m->h > MS_MAX_SIDE || !m->mines || m->mines > m->w * m->h - 9 || m->state > MS_LOST) return false;
    if (m->boom < -1 || m->boom >= m->w * m->h) m->boom = -1;
    m->flag_mode = m->flag_mode ? 1 : 0;
    return true;
}
static void place(ms_t *m, int sx, int sy) {
    uint32_t rng = m->seed;
    int n = m->w * m->h, placed = 0;
    while (placed < m->mines) {
        int i = (int)fun_rand_below(&rng, (uint32_t)n), x = i % m->w, y = i / m->w;
        if ((m->cell[i] & MS_MINE) || (x >= sx - 1 && x <= sx + 1 && y >= sy - 1 && y <= sy + 1)) continue;
        m->cell[i] |= MS_MINE; placed++;
    }
    for (int i = 0; i < n; ++i) {
        int x = i % m->w, y = i / m->w, c = 0;
        for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) {
            int nx = x + dx, ny = y + dy;
            if ((dx || dy) && nx >= 0 && ny >= 0 && nx < m->w && ny < m->h && (m->cell[ny * m->w + nx] & MS_MINE)) c++;
        }
        m->cell[i] = (uint8_t)((m->cell[i] & ~MS_COUNT) | c);
    }
    m->state = MS_PLAYING;
}
int ms_open(ms_t *m, int x, int y) {
    if (x < 0 || y < 0 || x >= m->w || y >= m->h || m->state == MS_WON || m->state == MS_LOST) return 0;
    int i = y * m->w + x;
    if (m->cell[i] & (MS_OPEN | MS_FLAG)) return 0;
    if (m->state == MS_READY) place(m, x, y);
    if (m->cell[i] & MS_MINE) {
        m->cell[i] |= MS_OPEN; m->boom = (int16_t)i; m->state = MS_LOST;
        return 1;
    }
    uint8_t stack[MS_MAX_SIDE * MS_MAX_SIDE];
    int sp = 0, opened = 0;
    m->cell[i] |= MS_OPEN; stack[sp++] = (uint8_t)i; opened++;
    while (sp) {                       /* each cell is pushed once (marked open on push), so sp <= w*h */
        int c = stack[--sp];
        if (m->cell[c] & MS_COUNT) continue;
        int cx = c % m->w, cy = c / m->w;
        for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) {
            int nx = cx + dx, ny = cy + dy;
            if (nx < 0 || ny < 0 || nx >= m->w || ny >= m->h) continue;
            int k = ny * m->w + nx;
            if (m->cell[k] & (MS_OPEN | MS_FLAG | MS_MINE)) continue;
            m->cell[k] |= MS_OPEN; stack[sp++] = (uint8_t)k; opened++;
        }
    }
    m->opened = (uint16_t)(m->opened + opened);
    if (m->opened == m->w * m->h - m->mines) m->state = MS_WON;
    return opened;
}
bool ms_flag(ms_t *m, int x, int y) {
    if (x < 0 || y < 0 || x >= m->w || y >= m->h || m->state == MS_WON || m->state == MS_LOST) return false;
    uint8_t *c = &m->cell[y * m->w + x];
    if (*c & MS_OPEN) return false;
    *c ^= MS_FLAG;
    m->flags = (uint16_t)(m->flags + ((*c & MS_FLAG) ? 1 : -1));
    return true;
}
bool ms_press(ms_t *m, int x, int y, bool long_press) {
    return (long_press || m->flag_mode) ? ms_flag(m, x, y) : ms_open(m, x, y) > 0;
}
