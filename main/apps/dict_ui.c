/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 20: shared dictionary result view, see dict_ui.h. */
#include "dict_ui.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "big_text.h"
#include "dict.h"
#include "notes_store.h"
#include "notes_text.h"
#include "ui_menu.h"

#define TXT_MAX 12288
#define SRC_MAX 200
#define LN_MAX 360
#define HITS 6
#define TEXT_BOTTOM 1036
#define PAGER_TOP 1042
#define MSG_Y 1098
#define BTN_Y 1141
enum { K_HEAD, K_POS, K_SENSE, K_EX };
typedef struct { uint16_t start, end; uint8_t kind; } span_t;

static const char *const DIR_ID[2] = {"vi-vi", "en-vi"};
static const char *const TAB_NAME[2] = {"Việt–Việt", "Anh–Việt"};

static struct {
    char word[96], stem[DICT_FOLD_MAX + 1];
    dict_t *d[2];
    dict_err_t err[2];
    bool tried[2];
    int nhit[2], tab, page, nsrc, nln, nsug;
    dict_hit_t hit[2][HITS];
    char txt[TXT_MAX];
    size_t txt_len;
    span_t src[SRC_MAX], ln[LN_MAX];
    bool wrap_big, wrapped, saved;
    char sug[6][DICT_LC_MAX + 1];
    char msg[96];
} S;

static char s_book[96];
static int s_body_y = 250;
void dv_set_book(const char *title) { snprintf(s_book, sizeof(s_book), "%s", title ? title : ""); }

static void open_dict(int i) {
    if (S.tried[i]) return;
    S.tried[i] = true;
    char path[96];
    snprintf(path, sizeof(path), "%s/%s", DICT_ROOT, DIR_ID[i]);
    S.err[i] = dict_open(path, &S.d[i]);
}
void dv_release(void) {
    for (int i = 0; i < 2; ++i) dict_close(S.d[i]);
    memset(&S, 0, sizeof(S));
}
const char *dv_word(void) { return S.word; }
static bool any_dict(void) { return S.d[0] || S.d[1]; }
bool dv_has_result(void) { return S.nhit[0] + S.nhit[1] > 0; }

/* ---------- text of the shown tab ---------- */
static int px_of(int kind) { return kind == K_HEAD ? 26 : kind == K_EX ? 20 : 22; }
static int pitch(void) { return big_len(ui_big_text_active(), 34); }
static int width_of(const char *s, size_t len, void *ctx) {
    char b[400];
    if (len > sizeof(b) - 1) len = sizeof(b) - 1;
    memcpy(b, s, len); b[len] = 0;
    return ui_text_fixed_width_px(ui_text_effective_px(*(int *)ctx), b);
}
static void rewrap(void) {
    S.nln = 0;
    S.wrap_big = ui_big_text_active();
    S.wrapped = true;
    for (int i = 0; i < S.nsrc && S.nln < LN_MAX; ++i) {
        const span_t *sp = &S.src[i];
        if ((sp->kind == K_HEAD || sp->kind == K_SENSE) && (size_t)(sp->end - sp->start) == strlen(S.word) && !strncasecmp(S.txt + sp->start, S.word, (size_t)(sp->end - sp->start))) continue;   /* the word is already shown above */
        int px = px_of(sp->kind), max_w = sp->kind == K_EX ? 540 : sp->kind == K_HEAD ? 588 : 576;
        text_span_t w[6];
        int n = text_wrap(S.txt + sp->start, (size_t)(sp->end - sp->start), max_w, width_of, &px, w, 6);
        if (sp->kind == K_HEAD || sp->kind == K_POS) n = n > 1 ? 1 : n;
        for (int k = 0; k < n && S.nln < LN_MAX; ++k)
            S.ln[S.nln++] = (span_t){(uint16_t)(sp->start + w[k].start), (uint16_t)(sp->start + w[k].end), sp->kind};
    }
}
static void add_src(size_t start, size_t end, int kind) {
    if (S.nsrc >= SRC_MAX || end <= start) return;
    S.src[S.nsrc++] = (span_t){(uint16_t)start, (uint16_t)end, (uint8_t)kind};
}
/// Entries of tab `t` -> S.txt + source lines. The first line of each entry is its headword.
static void load_tab(int t) {
    S.tab = t; S.page = 0; S.nsrc = 0; S.txt_len = 0; S.wrapped = false;
    static char buf[DICT_ENTRY_MAX + 8];
    for (int h = 0; h < S.nhit[t]; ++h) {
        int n = dict_read(S.d[t], &S.hit[t][h], buf, sizeof(buf));
        if (n <= 0 || S.txt_len + (size_t)n + 2 > TXT_MAX) break;
        size_t base = S.txt_len;
        memcpy(S.txt + base, buf, (size_t)n);
        S.txt_len += (size_t)n;
        S.txt[S.txt_len++] = '\n';
        size_t ls = base;
        bool first = true;
        for (size_t i = base; i < S.txt_len; ++i) {
            if (S.txt[i] != '\n') continue;
            size_t a = ls, e = i;
            ls = i + 1;
            if (e <= a) continue;
            int kind = first ? K_HEAD : S.txt[a] == '#' ? K_POS : 0;
            if (!first && S.txt[a] == '#') ++a;
            if (!kind) {
                size_t k = a;
                while (k < e && S.txt[k] == ' ') ++k;
                kind = k > a ? K_EX : K_SENSE;
                a = k;
            }
            add_src(a, e, kind);
            first = false;
        }
    }
    S.txt[S.txt_len] = 0;
}

/* ---------- lookup ---------- */
static bool has_accent(const char *w) {
    for (const unsigned char *p = (const unsigned char *)w; *p; ++p) if (*p >= 0x80) return true;
    return false;
}
static void find_all(const char *w) {
    for (int i = 0; i < 2; ++i) {
        S.nhit[i] = 0;
        if (S.d[i]) { int n = dict_find(S.d[i], w, S.hit[i], HITS); S.nhit[i] = n > 0 ? n : 0; }
    }
}
void dv_lookup(const char *word) {
    S.msg[0] = 0; S.stem[0] = 0; S.nsug = 0; S.saved = false;
    S.nhit[0] = S.nhit[1] = 0;
    size_t n = 0;
    while (word && (*word == ' ' || *word == '\n')) ++word;
    if (word) n = strlen(word);
    while (n && (word[n - 1] == ' ' || word[n - 1] == '\n')) --n;
    if (n >= sizeof(S.word)) { n = sizeof(S.word) - 1; while (n && ((unsigned char)word[n] & 0xC0) == 0x80) --n; }
    memcpy(S.word, word ? word : "", n); S.word[n] = 0;
    S.nsrc = 0; S.nln = 0; S.txt_len = 0; S.page = 0;
    open_dict(0); open_dict(1);
    if (!any_dict() || !S.word[0]) return;
    find_all(S.word);
    if (!dv_has_result() && !has_accent(S.word)) {                     /* running -> run */
        char st[6][DICT_FOLD_MAX + 1];
        int k = dict_stems(S.word, st, 6);
        for (int i = 0; i < k && !dv_has_result(); ++i) {
            find_all(st[i]);
            if (dv_has_result()) snprintf(S.stem, sizeof(S.stem), "%.31s", st[i]);
        }
    }
    if (!dv_has_result()) {                                            /* nothing: offer words that start the same way */
        for (int i = 0; i < 2 && S.nsug < 6; ++i)
            if (S.d[i]) {
                char tmp[6][DICT_LC_MAX + 1];
                int k = dict_suggest(S.d[i], S.word, tmp, 6 - S.nsug);
                for (int j = 0; j < k; ++j) {
                    bool dup = false;
                    for (int q = 0; q < S.nsug; ++q) dup |= !strcmp(S.sug[q], tmp[j]);
                    if (!dup && S.nsug < 6) snprintf(S.sug[S.nsug++], sizeof(S.sug[0]), "%.63s", tmp[j]);
                }
            }
        return;
    }
    int t = S.nhit[0] && S.nhit[1] ? (has_accent(S.word) ? 0 : 1) : S.nhit[0] ? 0 : 1;   /* a plain English word reads Anh–Việt first */
    load_tab(t);
}

/* ---------- save ---------- */
void dv_save_note(void) {
    const char *book_title = s_book;
    S.msg[0] = 0;
    if (!dv_has_result() || !S.txt_len) return;
    char text[NOTE_TEXT_MAX + 8];
    size_t n = (size_t)snprintf(text, sizeof(text), "Tra từ: %s (%s)%s%s\n", S.word, TAB_NAME[S.tab], book_title && book_title[0] ? " · " : "", book_title ? book_title : "");
    if (n >= 400) n = 400;
    for (int i = 0; i < S.nsrc; ++i) {
        const span_t *sp = &S.src[i];
        if (sp->kind == K_HEAD) continue;
        size_t len = (size_t)(sp->end - sp->start);
        if (n + len + 4 >= 1500) break;                                  /* a note keeps the start of the entry; the store takes 2047 */
        if (sp->kind == K_POS) text[n++] = '[';
        if (sp->kind == K_EX) { memcpy(text + n, "   ", 3); n += 3; }
        memcpy(text + n, S.txt + sp->start, len); n += len;
        if (sp->kind == K_POS) text[n++] = ']';
        text[n++] = '\n';
    }
    text[n] = 0;
    note_list_t list;
    bool damaged = false;
    note_list_init(&list, NOTES_KIND_NOTE);
    (void)note_list_load_ex(&list, NOTES_DIR, "notes", &damaged);
    extern int64_t fun_now(void);
    note_add_t r = note_list_add(&list, text, book_title, NULL, "Tra từ", NULL, 0, 0, fun_now());
    if (r == NOTE_ADD_OK) {
        if (damaged) note_list_set_aside(NOTES_DIR, "notes");
        bool ok = note_list_save(&list, NOTES_DIR, "notes");
        snprintf(S.msg, sizeof(S.msg), ok ? "Đã lưu vào Ghi chú" : "Không lưu được vào thẻ nhớ");
        S.saved = ok;
    } else snprintf(S.msg, sizeof(S.msg), r == NOTE_ADD_FULL ? "Sổ đã đủ 200 ghi chú, hãy xóa bớt" : "Không lưu được ghi chú");
    note_list_free(&list);
}

/* ---------- draw ---------- */
static int lines_per_page(EpdRect body) { return (TEXT_BOTTOM - (body.y + 112)) / pitch(); }
static int pages_of(EpdRect body) { int l = lines_per_page(body); l = l < 1 ? 1 : l; int p = (S.nln + l - 1) / l; return p ? p : 1; }
void dv_refresh_layout(void) { if (S.wrapped && S.wrap_big != ui_big_text_active()) rewrap(); }
static EpdRect tab_rect(int i, EpdRect body) { return (EpdRect){36 + i * 312, body.y, 300, 60}; }
static EpdRect sug_rect(int i, EpdRect body) { return (EpdRect){36, body.y + 150 + i * 70, 612, 62}; }
static EpdRect left_btn(void) { return (EpdRect){36, BTN_Y, 300, 58}; }
static EpdRect right_btn(void) { return (EpdRect){348, BTN_Y, 300, 58}; }

static void lines_msg(uint8_t *fb, EpdRect body, const char *a, const char *b, const char *c, const char *d) {
    const char *l[4] = {a, b, c, d};
    for (int i = 0; i < 4; ++i)
        if (l[i]) ui_text_box(fb, (EpdRect){36, body.y + 20 + i * big_len(ui_big_text_active(), 44), 612, big_len(ui_big_text_active(), 40)}, i ? 21 : 24, l[i], EPD_DRAW_ALIGN_CENTER, false);
}
void dv_draw(uint8_t *fb, EpdRect body, const char *right_label) {
    s_body_y = body.y;
    open_dict(0); open_dict(1);
    dv_refresh_layout();
    char line[160];
    if (!any_dict()) {
        const bool corrupt = S.err[0] == DICT_ERR_CORRUPT || S.err[1] == DICT_ERR_CORRUPT;
        lines_msg(fb, body, corrupt ? "Từ điển trên thẻ nhớ bị hỏng" : "Chưa có từ điển trên thẻ nhớ",
                  "Chép thư mục vi-vi (Việt–Việt) và en-vi", "(Anh–Việt) vào thẻ TF, thư mục /.readpico/dict/", "Tạo bằng tools/dict_build.py trên máy Mac");
    } else if (!S.word[0]) {
        lines_msg(fb, body, "Chạm «Gõ từ» để tra", NULL, NULL, NULL);
    } else if (!dv_has_result()) {
        snprintf(line, sizeof(line), "Không tìm thấy «%.60s»", S.word);
        ui_text_box(fb, (EpdRect){36, body.y + 20, 612, 54}, 26, line, EPD_DRAW_ALIGN_CENTER, false);
        if (S.nsug) ui_text_box(fb, (EpdRect){36, body.y + 96, 612, 40}, 21, "Có thể là:", EPD_DRAW_ALIGN_CENTER, false);
        for (int i = 0; i < S.nsug; ++i) {
            EpdRect r = sug_rect(i, body);
            ui_fill_round_rect(fb, r, 14, UI_GRAY_WHITE);
            ui_draw_control_frame(fb, r, 14, 0x58);
            ui_text_box(fb, (EpdRect){r.x + 20, r.y + 4, r.width - 40, r.height - 8}, 24, S.sug[i], EPD_DRAW_ALIGN_LEFT, false);
        }
        if (!S.d[0] || !S.d[1]) {
            snprintf(line, sizeof(line), "Chưa có từ điển %s (/.readpico/dict/%s)", TAB_NAME[S.d[0] ? 1 : 0], DIR_ID[S.d[0] ? 1 : 0]);
            ui_text_box(fb, (EpdRect){36, 1050, 612, 34}, 19, line, EPD_DRAW_ALIGN_CENTER, false);
        }
    } else {
        for (int i = 0; i < 2; ++i) {
            snprintf(line, sizeof(line), "%s · %s", TAB_NAME[i], S.d[i] ? (S.nhit[i] ? "có" : "–") : "chưa có");
            ui_draw_button(fb, tab_rect(i, body), line, S.tab == i);
        }
        snprintf(line, sizeof(line), S.stem[0] ? "%.50s  →  %.30s" : "%.80s", S.word, S.stem);
        ui_text_box(fb, (EpdRect){36, body.y + 68, 612, 40}, 24, line, EPD_DRAW_ALIGN_LEFT, false);
        if (!S.nhit[S.tab]) {
            snprintf(line, sizeof(line), S.d[S.tab] ? "Không có mục «%.40s» trong từ điển %s" : "Chưa có từ điển %s trên thẻ nhớ", S.d[S.tab] ? S.word : TAB_NAME[S.tab], TAB_NAME[S.tab]);
            ui_text_box(fb, (EpdRect){36, body.y + 140, 612, 40}, 21, line, EPD_DRAW_ALIGN_CENTER, false);
        } else {
            if (!S.wrapped) rewrap();
            const int lpp = lines_per_page(body), pt = pitch();
            const int np = pages_of(body);
            if (S.page >= np) S.page = np - 1;
            for (int i = 0; i < lpp; ++i) {
                int k = S.page * lpp + i;
                if (k >= S.nln) break;
                const span_t *sp = &S.ln[k];
                char b[400];
                size_t len = (size_t)(sp->end - sp->start);
                if (len > sizeof(b) - 1) len = sizeof(b) - 1;
                memcpy(b, S.txt + sp->start, len); b[len] = 0;
                EpdRect r = {36 + (sp->kind == K_EX ? 36 : sp->kind == K_HEAD ? 0 : 12), body.y + 112 + i * pt, 612 - (sp->kind == K_EX ? 36 : sp->kind == K_HEAD ? 0 : 12), pt};
                if (sp->kind == K_POS) ui_fill_round_rect(fb, (EpdRect){36, r.y + 2, 612, pt - 4}, 10, 0xD8);
                ui_text_box(fb, (EpdRect){r.x + (sp->kind == K_POS ? 12 : 0), r.y, r.width - 12, pt}, px_of(sp->kind), b, EPD_DRAW_ALIGN_LEFT, false);
            }
            if (np > 1) {
                snprintf(line, sizeof(line), "%d/%d", S.page + 1, np);
                ui_pager_draw_at(fb, line, S.page, np, false, -1, PAGER_TOP);
            }
        }
    }
    if (S.msg[0]) ui_text_box(fb, (EpdRect){36, MSG_Y, 612, 36}, 21, S.msg, EPD_DRAW_ALIGN_CENTER, false);
    ui_draw_button(fb, left_btn(), S.saved ? "Đã lưu" : "Lưu vào Ghi chú", dv_has_result() && !S.saved);
    ui_draw_button(fb, right_btn(), right_label, false);
}

/* ---------- input ---------- */
dv_act_t dv_tap(int x, int y, EpdRect body) {
    if (ui_rect_hit(right_btn(), x, y)) return DV_RIGHT;
    if (dv_has_result() && !S.saved && ui_rect_hit(left_btn(), x, y)) { dv_save_note(); return DV_REDRAW; }
    if (!any_dict() || !S.word[0]) return DV_NONE;
    if (!dv_has_result()) {
        for (int i = 0; i < S.nsug; ++i) if (ui_rect_hit(sug_rect(i, body), x, y)) { char w[DICT_LC_MAX + 1]; snprintf(w, sizeof(w), "%s", S.sug[i]); dv_lookup(w); return DV_REDRAW; }
        return DV_NONE;
    }
    for (int i = 0; i < 2; ++i) if (ui_rect_hit(tab_rect(i, body), x, y)) {
        if (i == S.tab || !S.nhit[i]) return DV_NONE;
        S.msg[0] = 0; S.saved = false;
        load_tab(i);
        return DV_REDRAW;
    }
    int np = pages_of(body);
    int target = np > 1 && S.nhit[S.tab] ? ui_pager_target(ui_pager_hit_at(x, y, PAGER_TOP), S.page, np) : -1;
    if (target >= 0 && target != S.page) { S.page = target; return DV_REDRAW; }
    return DV_NONE;
}
bool dv_swipe(int dir) {
    if (!dv_has_result() || !S.nhit[S.tab]) return false;
    int np = pages_of((EpdRect){36, s_body_y, 612, 0}), next = S.page + (dir == 2 ? 1 : dir == 3 ? -1 : 0);
    if (next < 0 || next >= np || next == S.page) return false;
    S.page = next;
    return true;
}
