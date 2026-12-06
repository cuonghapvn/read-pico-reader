/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 5a: game views of the "Tiện ích & Trò chơi" page: Sudoku, Minesweeper (Dò mìn), Caro (own code).
 * Logic in main/fun/sudoku_gen.c, minesweeper.c, caro_ai.c; the game in progress is saved on the TF card when the
 * view is left, before lock and on a new game, and resumed next time. Touch only: Minesweeper has a flag-mode toggle
 * (a long press flags directly and never opens, ms_press). Caro (5b-2): vs computer or two players on one device,
 * "Đi lại" takes back moves from a 16-move history kept in the save. Grayscale drawing: clues on light gray, selection inverted, conflicts mid gray with a bar.
 * E-ink: a move repaints only the board rectangle; a new game uses a full refresh.
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "caro_ai.h"
#include "fun_store.h"
#include "fun_ui.h"
#include "minesweeper.h"
#include "sudoku_gen.h"
#include "ui_kit.h"

#define SUDOKU_MAGIC 0x53554431u  /* "SUD1" */
#define MINES_MAGIC 0x4D494E31u   /* "MIN1" */
#define CARO_MAGIC 0x43415231u    /* "CAR1" */
#define GAME_VERSION 1
#define CARO_VERSION 2    /* 5b-2: mode + move history appended; a version 1 save loads as a prefix */

static void thick_hline(uint8_t *fb, int x, int y, int w, int t, uint8_t c) { epd_fill_rect((EpdRect){x, y - t / 2, w, t}, c, fb); }
static void thick_vline(uint8_t *fb, int x, int y, int h, int t, uint8_t c) { epd_fill_rect((EpdRect){x - t / 2, y, t, h}, c, fb); }

/* ================= Sudoku ================= */
#define SU_X 36
#define SU_Y 206
#define SU_CELL 68
#define SU_PAD_Y 846
#define SU_NOTES_BTN ((EpdRect){36, 946, 288, 80})
#define SU_CLEAR_BTN ((EpdRect){360, 946, 288, 80})
#define SU_AREA ((EpdRect){36, 160, 612, 870})
static sudoku_game_t s_su;
static bool s_su_have, s_su_choose;
static const char *const s_levels[3] = {"Dễ", "Vừa", "Khó"};

static void su_save(void) { if (s_su_have) fun_note_save(fun_store_save("sudoku", SUDOKU_MAGIC, GAME_VERSION, &s_su, sizeof(s_su))); }
static void su_enter(void) {
    s_su_choose = false;
    s_su_have = fun_store_load("sudoku", SUDOKU_MAGIC, GAME_VERSION, &s_su, sizeof(s_su)) && sudoku_game_valid(&s_su);
    if (!s_su_have) s_su_choose = true;
}
static void su_leave(void) { su_save(); }
static void su_render(uint8_t *fb) {
    if (s_su_choose) {
        fun_header(fb, "Sudoku · Ván mới", NULL);
        ui_text_box(fb, (EpdRect){36, 200, 612, 40}, 24, "Chọn độ khó", EPD_DRAW_ALIGN_CENTER, false);
        static const char *const hints[3] = {"38 ô gợi ý", "30 ô gợi ý", "25 ô gợi ý, cần suy luận nhiều"};
        for (int i = 0; i < 3; ++i) {
            ui_draw_button(fb, (EpdRect){132, 280 + i * 150, 420, 96}, s_levels[i], false);
            ui_text_box(fb, (EpdRect){36, 380 + i * 150, 612, 34}, 18, hints[i], EPD_DRAW_ALIGN_CENTER, false);
        }
        if (s_su_have) ui_draw_button(fb, FUN_BTN_CENTER, "Chơi tiếp ván cũ", false);
        return;
    }
    fun_header(fb, "Sudoku", "Ván mới");
    char line[80];
    if (s_su.solved) snprintf(line, sizeof(line), "Hoàn thành mức %s sau %u nước!", s_levels[s_su.level], (unsigned)s_su.moves);
    else snprintf(line, sizeof(line), "Mức %s · %u nước%s", s_levels[s_su.level], (unsigned)s_su.moves, s_su.notes_mode ? " · đang ghi chú" : "");
    ui_text_box(fb, (EpdRect){36, 164, 612, 36}, 20, line, EPD_DRAW_ALIGN_CENTER, false);
    for (int i = 0; i < 81; ++i) {
        EpdRect c = {SU_X + (i % 9) * SU_CELL, SU_Y + (i / 9) * SU_CELL, SU_CELL, SU_CELL};
        bool sel = i == s_su.selected && !s_su.solved, bad = sudoku_conflict(s_su.cell, i);
        uint8_t fill = sel ? 0x30 : bad ? 0xB0 : s_su.given[i] ? 0xE4 : 0xFF;
        char d[2] = {s_su.cell[i] ? (char)('0' + s_su.cell[i]) : 0, 0};
        fun_cell_text(fb, c, s_su.given[i] ? 40 : 38, d, fill);
        if (bad && !sel) epd_fill_rect((EpdRect){c.x + 18, c.y + c.height - 12, c.width - 36, 4}, 0x00, fb);
        if (!s_su.cell[i] && s_su.notes[i]) {
            for (int n = 1; n <= 9; ++n) if (s_su.notes[i] >> n & 1) {
                char t[2] = {(char)('0' + n), 0};
                ui_text_box(fb, (EpdRect){c.x + 3 + ((n - 1) % 3) * 21, c.y + 3 + ((n - 1) / 3) * 21, 20, 20}, 14, t, EPD_DRAW_ALIGN_CENTER, sel);
            }
        }
    }
    for (int k = 0; k <= 9; ++k) {
        int t = k % 3 ? 1 : 4; uint8_t col = k % 3 ? 0x90 : 0x10;
        thick_hline(fb, SU_X, SU_Y + k * SU_CELL, 9 * SU_CELL, t, col);
        thick_vline(fb, SU_X + k * SU_CELL, SU_Y, 9 * SU_CELL, t, col);
    }
    for (int k = 0; k < 9; ++k) {
        char d[2] = {(char)('1' + k), 0};
        ui_draw_button(fb, (EpdRect){36 + k * 68, SU_PAD_Y, 64, 80}, d, false);
    }
    ui_draw_button(fb, SU_NOTES_BTN, s_su.notes_mode ? "Ghi chú: Bật" : "Ghi chú: Tắt", s_su.notes_mode);
    ui_draw_button(fb, SU_CLEAR_BTN, "Xóa ô", false);
    ui_text_box(fb, (EpdRect){36, 1040, 612, 32}, 18, "Chạm ô rồi chọn số. Ô xám có vạch là trùng hàng, cột hoặc vùng.", EPD_DRAW_ALIGN_CENTER, false);
}
static app_redraw_t su_tap(app_ctx_t *ctx, int x, int y, bool long_press) {
    if (long_press) return APP_REDRAW_NONE;
    if (s_su_choose) {
        for (int i = 0; i < 3; ++i) if (ui_rect_hit((EpdRect){132, 280 + i * 150, 420, 96}, x, y)) {
            sudoku_new_game(&s_su, fun_seed(), (sudoku_level_t)i);
            s_su_have = true; s_su_choose = false; su_save();
            return APP_REDRAW_FULL;
        }
        if (s_su_have && ui_rect_hit(FUN_BTN_CENTER, x, y)) { s_su_choose = false; return APP_REDRAW_PAGE; }
        return APP_REDRAW_NONE;
    }
    if (fun_header_action_hit(x, y)) { su_save(); s_su_choose = true; return APP_REDRAW_PAGE; }
    if (x >= SU_X && y >= SU_Y && x < SU_X + 9 * SU_CELL && y < SU_Y + 9 * SU_CELL) {
        int i = (y - SU_Y) / SU_CELL * 9 + (x - SU_X) / SU_CELL;
        if (i == s_su.selected || s_su.solved) return APP_REDRAW_NONE;
        s_su.selected = (uint8_t)i;
        return fun_repaint(ctx, (EpdRect){SU_X - 2, SU_Y - 2, 9 * SU_CELL + 4, 9 * SU_CELL + 4});
    }
    if (ui_rect_hit(SU_NOTES_BTN, x, y)) { s_su.notes_mode ^= 1; return fun_repaint(ctx, SU_AREA); }
    int digit = -1;
    if (ui_rect_hit(SU_CLEAR_BTN, x, y)) digit = 0;
    for (int k = 0; k < 9; ++k) if (ui_rect_hit((EpdRect){36 + k * 68, SU_PAD_Y, 64, 80}, x, y)) digit = k + 1;
    if (digit >= 0 && sudoku_input(&s_su, digit)) {
        if (s_su.solved) su_save();
        return fun_repaint(ctx, SU_AREA);
    }
    return APP_REDRAW_NONE;
}
static bool su_back(void) { if (!s_su_choose || !s_su_have) return false; s_su_choose = false; return true; }
const fun_view_t fun_sudoku_view = {"Sudoku", su_enter, su_leave, su_render, su_tap, NULL, su_back, NULL};

/* ================= Minesweeper ================= */
#define MS_Y 206
#define MS_FLAG_BTN ((EpdRect){36, 850, 612, 84})
static ms_t s_ms;
static int ms_cell(void) { return s_ms.w > 9 ? 38 : 68; }
static int ms_x0(void) { return (FUN_W - ms_cell() * s_ms.w) / 2; }
static EpdRect ms_board(void) { return (EpdRect){ms_x0() - 2, 160, ms_cell() * s_ms.w + 4, MS_Y - 160 + ms_cell() * s_ms.h + 2}; }

static void ms_save(void) { fun_note_save(fun_store_save("mines", MINES_MAGIC, GAME_VERSION, &s_ms, sizeof(s_ms))); }
static void ms_start(int side) { ms_new(&s_ms, side, side, side > 9 ? 40 : 10, fun_seed()); }
static void ms_enter(void) {
    if (!fun_store_load("mines", MINES_MAGIC, GAME_VERSION, &s_ms, sizeof(s_ms)) || !ms_valid(&s_ms)) ms_start(9);
}
static void ms_leave(void) { ms_save(); }
static void draw_flag(uint8_t *fb, int cx, int cy, int s) {
    thick_vline(fb, cx - s / 4, cy - s / 2, s, 3, 0x10);
    for (int k = 0; k < s / 2; ++k) epd_draw_hline(cx - s / 4, cy - s / 2 + k, s / 2 - abs(k - s / 4) * 2 + 1, 0x10, fb);
    thick_hline(fb, cx - s / 2, cy + s / 2, s, 3, 0x10);
}
static void ms_render(uint8_t *fb) {
    fun_header(fb, "Dò mìn", "Ván mới");
    char line[96];
    const char *state = s_ms.state == MS_WON ? "Thắng rồi!" : s_ms.state == MS_LOST ? "Trúng mìn! Bấm «Ván mới»" : s_ms.state == MS_READY ? "Chạm ô bất kỳ để bắt đầu" : "Đang chơi";
    snprintf(line, sizeof(line), "%dx%d · Mìn còn %d · %s", s_ms.w, s_ms.h, (int)s_ms.mines - (int)s_ms.flags, state);
    ui_text_box(fb, (EpdRect){36, 164, 612, 36}, 20, line, EPD_DRAW_ALIGN_CENTER, false);
    int cs = ms_cell(), x0 = ms_x0(), px = cs > 40 ? 34 : 22;
    for (int i = 0; i < s_ms.w * s_ms.h; ++i) {
        EpdRect c = {x0 + (i % s_ms.w) * cs, MS_Y + (i / s_ms.w) * cs, cs, cs};
        uint8_t v = s_ms.cell[i];
        bool show_mine = (v & MS_MINE) && s_ms.state == MS_LOST;
        if (i == s_ms.boom) epd_fill_rect(c, 0x00, fb);
        else if (v & MS_OPEN) {
            char d[2] = {(v & MS_COUNT) ? (char)('0' + (v & MS_COUNT)) : 0, 0};
            fun_cell_text(fb, c, px, d, 0xFF);
        } else {
            epd_fill_rect(c, 0xC4, fb);
            epd_fill_rect((EpdRect){c.x + 2, c.y + 2, c.width - 4, 3}, 0xEC, fb);
            if ((v & MS_FLAG) && !show_mine) draw_flag(fb, c.x + cs / 2, c.y + cs / 2, cs / 2);
        }
        if (show_mine) epd_fill_circle(c.x + cs / 2, c.y + cs / 2, cs / 4, i == s_ms.boom ? 0xFF : 0x10, fb);
        if ((v & MS_FLAG) && s_ms.state == MS_LOST && !(v & MS_MINE)) {        /* wrong flag */
            epd_draw_line(c.x + 6, c.y + 6, c.x + cs - 6, c.y + cs - 6, 0x10, fb);
            epd_draw_line(c.x + cs - 6, c.y + 6, c.x + 6, c.y + cs - 6, 0x10, fb);
        }
    }
    for (int k = 0; k <= s_ms.w; ++k) thick_vline(fb, x0 + k * cs, MS_Y, s_ms.h * cs, k % s_ms.w ? 1 : 3, k % s_ms.w ? 0x80 : 0x20);
    for (int k = 0; k <= s_ms.h; ++k) thick_hline(fb, x0, MS_Y + k * cs, s_ms.w * cs, k % s_ms.h ? 1 : 3, k % s_ms.h ? 0x80 : 0x20);
    ui_draw_button(fb, MS_FLAG_BTN, s_ms.flag_mode ? "Cắm cờ: Bật" : "Cắm cờ: Tắt (hoặc giữ ô)", s_ms.flag_mode);
    ui_draw_button(fb, FUN_BTN_LEFT, "Ván mới 9x9", s_ms.w == 9);
    ui_draw_button(fb, FUN_BTN_RIGHT, "Ván mới 16x16", s_ms.w == 16);
}
static app_redraw_t ms_tap(app_ctx_t *ctx, int x, int y, bool long_press) {
    if (fun_header_action_hit(x, y) && !long_press) { ms_start(s_ms.w); ms_save(); return APP_REDRAW_FULL; }
    if (!long_press && ui_rect_hit(FUN_BTN_LEFT, x, y)) { ms_start(9); ms_save(); return APP_REDRAW_FULL; }
    if (!long_press && ui_rect_hit(FUN_BTN_RIGHT, x, y)) { ms_start(16); ms_save(); return APP_REDRAW_FULL; }
    if (!long_press && ui_rect_hit(MS_FLAG_BTN, x, y)) { s_ms.flag_mode ^= 1; return fun_repaint(ctx, MS_FLAG_BTN); }
    int cs = ms_cell(), x0 = ms_x0();
    if (x < x0 || y < MS_Y || x >= x0 + cs * s_ms.w || y >= MS_Y + cs * s_ms.h) return APP_REDRAW_NONE;
    int cx = (x - x0) / cs, cy = (y - MS_Y) / cs;
    bool changed = ms_press(&s_ms, cx, cy, long_press);
    if (!changed) return APP_REDRAW_NONE;
    if (s_ms.state == MS_WON || s_ms.state == MS_LOST) ms_save();
    return fun_repaint(ctx, ms_board());
}
const fun_view_t fun_mines_view = {"Dò mìn", ms_enter, ms_leave, ms_render, ms_tap, NULL, NULL, NULL};

/* ================= Caro ================= */
#define CA_X 42
#define CA_Y 206
#define CA_CELL 40
#define CA_AREA ((EpdRect){36, 160, 612, 900})   /* board, status line and the undo count on the button */
static caro_t s_ca;
#define CA_UNDO_BTN FUN_BTN_LEFT
#define CA_MODE_BTN FUN_BTN_RIGHT
static void ca_save(void) { fun_note_save(fun_store_save("caro", CARO_MAGIC, CARO_VERSION, &s_ca, sizeof(s_ca))); }
static void ca_enter(void) {
    caro_new(&s_ca);
    bool ok = fun_store_load("caro", CARO_MAGIC, CARO_VERSION, &s_ca, sizeof(s_ca)) ||
              fun_store_load("caro", CARO_MAGIC, GAME_VERSION, &s_ca, CARO_V1_SIZE);   /* 5a save: no history */
    if (!ok || !caro_valid(&s_ca)) caro_new(&s_ca);
}
static void ca_restart(uint8_t mode) { caro_new(&s_ca); s_ca.mode = mode; ca_save(); }
static void ca_leave(void) { ca_save(); }
static void ca_center(int i, int *x, int *y) { *x = CA_X + (i % CARO_N) * CA_CELL + CA_CELL / 2; *y = CA_Y + (i / CARO_N) * CA_CELL + CA_CELL / 2; }
static void ca_render(uint8_t *fb) {
    fun_header(fb, "Cờ caro", "Ván mới");
    const char *state;
    if (s_ca.mode == CARO_TWO_PLAYERS)
        state = s_ca.winner == CARO_X ? "X thắng!" : s_ca.winner == CARO_O ? "O thắng!" : s_ca.winner == 3 ? "Hòa: bàn cờ đã kín" :
                s_ca.turn == CARO_X ? "2 người · Lượt X" : "2 người · Lượt O";
    else state = s_ca.winner == CARO_X ? "Bạn thắng!" : s_ca.winner == CARO_O ? "Máy thắng. Bấm «Ván mới» để chơi lại" :
                 s_ca.winner == 3 ? "Hòa: bàn cờ đã kín" : s_ca.moves ? "Lượt bạn (X) · máy là O" : "Bạn đi trước (X)";
    ui_text_box(fb, (EpdRect){36, 164, 612, 36}, 20, state, EPD_DRAW_ALIGN_CENTER, false);
    for (int k = 0; k <= CARO_N; ++k) {
        int t = k % CARO_N ? 1 : 3; uint8_t c = k % CARO_N ? 0x90 : 0x20;
        thick_hline(fb, CA_X, CA_Y + k * CA_CELL, CARO_N * CA_CELL, t, c);
        thick_vline(fb, CA_X + k * CA_CELL, CA_Y, CARO_N * CA_CELL, t, c);
    }
    for (int i = 0; i < CARO_CELLS; ++i) {
        int x, y; ca_center(i, &x, &y);
        if (s_ca.b[i] == CARO_X) {
            for (int w = -2; w <= 2; ++w) { epd_draw_line(x - 12 + w, y - 12, x + 12 + w, y + 12, 0x00, fb); epd_draw_line(x + 12 + w, y - 12, x - 12 + w, y + 12, 0x00, fb); }
        } else if (s_ca.b[i] == CARO_O) {
            for (int r = 11; r <= 15; ++r) epd_draw_circle(x, y, r, 0x00, fb);
        }
    }
    if (s_ca.last >= 0) {
        int x, y; ca_center(s_ca.last, &x, &y);
        ui_draw_control_frame(fb, (EpdRect){x - CA_CELL / 2 + 2, y - CA_CELL / 2 + 2, CA_CELL - 4, CA_CELL - 4}, 4, 0x40);
    }
    if (s_ca.winner == CARO_X || s_ca.winner == CARO_O) {
        int x0, y0, x1, y1; ca_center(s_ca.win_from, &x0, &y0); ca_center(s_ca.win_to, &x1, &y1);
        for (int w = -2; w <= 2; ++w) { epd_draw_line(x0 + w, y0, x1 + w, y1, 0x70, fb); epd_draw_line(x0, y0 + w, x1, y1 + w, 0x70, fb); }
    }
    ui_text_box(fb, (EpdRect){36, 836, 612, 34}, 19, "Năm quân liền nhau theo hàng ngang, dọc hoặc chéo là thắng.", EPD_DRAW_ALIGN_CENTER, false);
    ui_text_box(fb, (EpdRect){36, 872, 612, 34}, 19, "Ô có khung là nước vừa đi. Ván được lưu khi thoát.", EPD_DRAW_ALIGN_CENTER, false);
    char undo[32];
    snprintf(undo, sizeof(undo), s_ca.hist_n ? "Đi lại (%u)" : "Đi lại", (unsigned)s_ca.hist_n);
    ui_draw_button(fb, CA_UNDO_BTN, undo, false);
    ui_draw_button(fb, CA_MODE_BTN, s_ca.mode == CARO_TWO_PLAYERS ? "Ván mới: đấu máy" : "Ván mới: 2 người", false);
}
static app_redraw_t ca_tap(app_ctx_t *ctx, int x, int y, bool long_press) {
    if (long_press) return APP_REDRAW_NONE;
    if (fun_header_action_hit(x, y)) { ca_restart(s_ca.mode); return APP_REDRAW_FULL; }
    if (ui_rect_hit(CA_MODE_BTN, x, y)) { ca_restart(s_ca.mode == CARO_TWO_PLAYERS ? CARO_VS_AI : CARO_TWO_PLAYERS); return APP_REDRAW_FULL; }
    if (ui_rect_hit(CA_UNDO_BTN, x, y)) {
        if (!caro_undo_turn(&s_ca)) return APP_REDRAW_NONE;
        ca_save();
        return fun_repaint(ctx, CA_AREA);
    }
    if (x < CA_X || y < CA_Y || x >= CA_X + CARO_N * CA_CELL || y >= CA_Y + CARO_N * CA_CELL) return APP_REDRAW_NONE;
    int i = (y - CA_Y) / CA_CELL * CARO_N + (x - CA_X) / CA_CELL;
    bool two = s_ca.mode == CARO_TWO_PLAYERS;
    if ((!two && s_ca.turn != CARO_X) || !caro_play(&s_ca, i)) return APP_REDRAW_NONE;
    if (!two && !s_ca.winner) caro_play(&s_ca, caro_ai_move(&s_ca, CARO_O));
    if (s_ca.winner) ca_save();
    return fun_repaint(ctx, CA_AREA);
}
const fun_view_t fun_caro_view = {"Cờ caro", ca_enter, ca_leave, ca_render, ca_tap, NULL, NULL, NULL};
