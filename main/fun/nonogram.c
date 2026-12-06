/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 5b-1: Nonogram, see nonogram.h. */
#include "nonogram.h"
#include <string.h>
#include "fun_blob.h"

int ng_line_clues(const uint8_t *cells, int n, int stride, uint8_t out[NG_MAX_CLUES]) {
    int k = 0, run = 0;
    for (int i = 0; i <= n; ++i) {
        if (i < n && cells[i * stride] == NG_FILL) { run++; continue; }
        if (run && k < NG_MAX_CLUES) out[k++] = (uint8_t)run;
        run = 0;
    }
    return k;
}

typedef struct {
    const uint8_t *clue, *line;
    int k, n, found;
    uint8_t tmp[NG_MAX], can_f[NG_MAX], can_e[NG_MAX];
} ls_t;

static void ls_rec(ls_t *s, int ci, int pos) {
    if (ci == s->k) {
        for (int i = pos; i < s->n; ++i) if (s->line[i] == NG_FILL) return;
        for (int i = 0; i < pos; ++i) { if (s->tmp[i]) s->can_f[i] = 1; else s->can_e[i] = 1; }
        for (int i = pos; i < s->n; ++i) s->can_e[i] = 1;
        s->found++;
        return;
    }
    int len = s->clue[ci], rest = 0;
    for (int j = ci + 1; j < s->k; ++j) rest += s->clue[j] + 1;
    for (int st = pos; st + len + rest <= s->n; ++st) {
        if (st > pos && s->line[st - 1] == NG_FILL) break;      /* the gap before the block would cover a fill */
        int end = st + len;
        bool ok = !(end < s->n && s->line[end] == NG_FILL);
        for (int i = st; ok && i < end; ++i) if (s->line[i] == NG_CROSS) ok = false;
        if (!ok) continue;
        for (int i = pos; i < st; ++i) s->tmp[i] = 0;
        for (int i = st; i < end; ++i) s->tmp[i] = 1;
        if (end < s->n) s->tmp[end] = 0;
        ls_rec(s, ci + 1, end < s->n ? end + 1 : end);
    }
}

int ng_line_solve(const uint8_t *clue, int k, uint8_t *line, int n) {
    ls_t s;
    memset(&s, 0, sizeof(s));
    s.clue = clue; s.line = line; s.k = k; s.n = n;
    ls_rec(&s, 0, 0);
    if (!s.found) return -1;
    int changed = 0;
    for (int i = 0; i < n; ++i) {
        if (line[i] != NG_UNKNOWN) continue;
        if (s.can_f[i] && !s.can_e[i]) { line[i] = NG_FILL; changed++; }
        else if (s.can_e[i] && !s.can_f[i]) { line[i] = NG_CROSS; changed++; }
    }
    return changed;
}

int ng_logic_solve(int n, const uint8_t *sol, uint8_t *grid) {
    uint8_t rc[NG_MAX][NG_MAX_CLUES], cc[NG_MAX][NG_MAX_CLUES], rk[NG_MAX], ck[NG_MAX], line[NG_MAX];
    for (int i = 0; i < n; ++i) { rk[i] = (uint8_t)ng_line_clues(sol + i * n, n, 1, rc[i]); ck[i] = (uint8_t)ng_line_clues(sol + i, n, n, cc[i]); }
    memset(grid, NG_UNKNOWN, (size_t)(n * n));
    for (;;) {
        int changed = 0;
        for (int pass = 0; pass < 2; ++pass) for (int i = 0; i < n; ++i) {
            int stride = pass ? n : 1, base = pass ? i : i * n;
            for (int j = 0; j < n; ++j) line[j] = grid[base + j * stride];
            int r = ng_line_solve(pass ? cc[i] : rc[i], pass ? ck[i] : rk[i], line, n);
            if (r < 0) return -1;
            if (!r) continue;
            changed += r;
            for (int j = 0; j < n; ++j) grid[base + j * stride] = line[j];
        }
        if (!changed) break;
    }
    for (int i = 0; i < n * n; ++i) if (grid[i] == NG_UNKNOWN) return 0;
    return 1;
}

bool ng_generate(ng_t *g, int n, uint32_t seed) {
    if (n < 5 || n > NG_MAX) return false;
    memset(g, 0, sizeof(*g));
    g->n = (uint8_t)n; g->seed = seed ? seed : 1u;
    uint32_t rng = g->seed;
    uint8_t grid[NG_MAX * NG_MAX];
    for (int attempt = 0; attempt < 4000; ++attempt) {
        int density = 52 + attempt / 2;
        if (density > 90) density = 90;
        for (int i = 0; i < n * n; ++i) g->sol[i] = fun_rand_below(&rng, 100) < (uint32_t)density;
        g->tries = (uint16_t)(attempt + 1);
        if (ng_logic_solve(n, g->sol, grid) == 1) return true;
    }
    memset(g->sol, 1, sizeof(g->sol));             /* never reached in practice; a full grid is trivially solvable */
    return true;
}

bool ng_valid(ng_t *g) {
    if (g->n < 5 || g->n > NG_MAX) return false;
    for (int i = 0; i < g->n * g->n; ++i) if (g->sol[i] > 1 || g->cell[i] > NG_CROSS) return false;
    g->cross_mode = g->cross_mode ? 1 : 0; g->solved = g->solved ? 1 : 0;
    return true;
}

bool ng_tap(ng_t *g, int index) {
    if (g->solved || index < 0 || index >= g->n * g->n) return false;
    uint8_t want = g->cross_mode ? NG_CROSS : NG_FILL;
    g->cell[index] = g->cell[index] == want ? NG_UNKNOWN : want;
    g->moves++;
    bool done = true;
    for (int i = 0; i < g->n * g->n && done; ++i) done = (g->cell[i] == NG_FILL) == (g->sol[i] == 1);
    g->solved = done;
    return true;
}

int ng_clues(const ng_t *g, int line, bool column, uint8_t out[NG_MAX_CLUES]) {
    if (line < 0 || line >= g->n) return 0;
    return column ? ng_line_clues(g->sol + line, g->n, g->n, out) : ng_line_clues(g->sol + line * g->n, g->n, 1, out);
}
