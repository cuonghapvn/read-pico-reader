/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 5b-1: second batch of game views on the "Tiện ích & Trò chơi" page: Nonogram, Bắn tàu (Sea Battle),
 * Cờ 3x3 (Tic Tac Toe), 2048, Xúc xắc (own code). Logic in main/fun/nonogram.c, seabattle.c, tictactoe.c, g2048.c,
 * dice.c (host test tools/fun2_host_test.py). Same rules as app_fun_games.c: the game is saved on the TF card when the
 * view is left, before lock, on a new game and when a game ends; a move repaints only the board rectangle, a new
 * game uses a full refresh. Touch only; 2048 also takes swipes on the page (app_fun.c passes them through).
 */
#include <stdio.h>
#include <string.h>
#include "dice.h"
#include "fun_store.h"
#include "fun_ui.h"
#include "g2048.h"
#include "nonogram.h"
#include "seabattle.h"
#include "tictactoe.h"
#include "ui_kit.h"

#define NONO_MAGIC 0x4E4F4E31u   /* "NON1" */
#define SEA_MAGIC 0x53454131u    /* "SEA1" */
#define TTT_MAGIC 0x54545431u    /* "TTT1" */
#define G2048_MAGIC 0x32303431u  /* "2041" */
#define DICE_MAGIC 0x44494331u   /* "DIC1" */
#define GAME_VERSION 1

static void hline(uint8_t *fb, int x, int y, int w, int t, uint8_t c) { epd_fill_rect((EpdRect){x, y - t / 2, w, t}, c, fb); }
static void vline(uint8_t *fb, int x, int y, int h, int t, uint8_t c) { epd_fill_rect((EpdRect){x - t / 2, y, t, h}, c, fb); }
static void draw_x(uint8_t *fb, int cx, int cy, int r, int w, uint8_t c) {
    for (int k = -w / 2; k <= w / 2; ++k) { epd_draw_line(cx - r + k, cy - r, cx + r + k, cy + r, c, fb); epd_draw_line(cx + r + k, cy - r, cx - r + k, cy + r, c, fb); }
}
static void grid_lines(uint8_t *fb, int x0, int y0, int cs, int n, int major) {
    for (int k = 0; k <= n; ++k) {
        bool big = k == 0 || k == n || (major && k % major == 0);
        hline(fb, x0, y0 + k * cs, n * cs, big ? 3 : 1, big ? 0x20 : 0x90);
        vline(fb, x0 + k * cs, y0, n * cs, big ? 3 : 1, big ? 0x20 : 0x90);
    }
}

/* ================= Nonogram ================= */
#define NG_SLOT 30
#define NG_AREA ((EpdRect){36, 160, 612, 690})
static ng_t s_ng;
static bool s_ng_have, s_ng_choose;
static const int s_ng_sides[3] = {5, 8, 10};
static int ng_clue_w(void) { return (s_ng.n + 1) / 2 * NG_SLOT + 8; }
static int ng_cell(void) { int c = (612 - ng_clue_w()) / s_ng.n; return c > 80 ? 80 : c; }
static int ng_x0(void) { return (FUN_W - ng_clue_w() - ng_cell() * s_ng.n) / 2 + ng_clue_w(); }
static int ng_y0(void) { return 214 + ng_clue_w(); }

static void ng_save(void) { if (s_ng_have) fun_note_save(fun_store_save("nonogram", NONO_MAGIC, GAME_VERSION, &s_ng, sizeof(s_ng))); }
static void ng_enter(void) {
    s_ng_have = fun_store_load("nonogram", NONO_MAGIC, GAME_VERSION, &s_ng, sizeof(s_ng)) && ng_valid(&s_ng);
    s_ng_choose = !s_ng_have;
}
static void ng_leave(void) { ng_save(); }
static void ng_render(uint8_t *fb) {
    if (s_ng_choose) {
        fun_header(fb, "Nonogram · Ván mới", NULL);
        ui_text_box(fb, (EpdRect){36, 200, 612, 40}, 24, "Chọn cỡ bảng", EPD_DRAW_ALIGN_CENTER, false);
        static const char *const labels[3] = {"5x5", "8x8", "10x10"};
        static const char *const hints[3] = {"Làm quen", "Vừa sức", "Cần suy luận nhiều"};
        for (int i = 0; i < 3; ++i) {
            ui_draw_button(fb, (EpdRect){132, 280 + i * 150, 420, 96}, labels[i], false);
            ui_text_box(fb, (EpdRect){36, 380 + i * 150, 612, 34}, 18, hints[i], EPD_DRAW_ALIGN_CENTER, false);
        }
        ui_text_box(fb, (EpdRect){36, 760, 612, 64}, 18, "Mọi câu đố giải được chỉ bằng suy luận theo hàng và cột, có đúng một lời giải.", EPD_DRAW_ALIGN_CENTER, false);
        if (s_ng_have) ui_draw_button(fb, FUN_BTN_CENTER, "Chơi tiếp ván cũ", false);
        return;
    }
    fun_header(fb, "Nonogram", "Ván mới");
    char line[80];
    if (s_ng.solved) snprintf(line, sizeof(line), "Hoàn thành bảng %dx%d sau %u lần chạm!", s_ng.n, s_ng.n, (unsigned)s_ng.moves);
    else snprintf(line, sizeof(line), "%dx%d · %u lần chạm · đang %s", s_ng.n, s_ng.n, (unsigned)s_ng.moves, s_ng.cross_mode ? "đánh dấu ô trống" : "tô ô");
    ui_text_box(fb, (EpdRect){36, 164, 612, 36}, 20, line, EPD_DRAW_ALIGN_CENTER, false);
    int n = s_ng.n, cs = ng_cell(), x0 = ng_x0(), y0 = ng_y0(), px = cs < 50 ? 20 : 24;
    epd_fill_rect((EpdRect){x0 - ng_clue_w(), y0, ng_clue_w() - 4, n * cs}, 0xEC, fb);
    epd_fill_rect((EpdRect){x0, y0 - ng_clue_w(), n * cs, ng_clue_w() - 4}, 0xEC, fb);
    for (int l = 0; l < n; ++l) {
        uint8_t cl[NG_MAX_CLUES];
        int k = ng_clues(&s_ng, l, false, cl);
        if (!k) { cl[0] = 0; k = 1; }
        for (int j = 0; j < k; ++j) {
            char t[4]; snprintf(t, sizeof(t), "%d", cl[j]);
            ui_text_box(fb, (EpdRect){x0 - 6 - (k - j) * NG_SLOT, y0 + l * cs, NG_SLOT, cs}, px, t, EPD_DRAW_ALIGN_CENTER, false);
        }
        k = ng_clues(&s_ng, l, true, cl);
        if (!k) { cl[0] = 0; k = 1; }
        for (int j = 0; j < k; ++j) {
            char t[4]; snprintf(t, sizeof(t), "%d", cl[j]);
            ui_text_box(fb, (EpdRect){x0 + l * cs, y0 - 6 - (k - j) * NG_SLOT, cs, NG_SLOT}, px, t, EPD_DRAW_ALIGN_CENTER, false);
        }
    }
    for (int i = 0; i < n * n; ++i) {
        EpdRect c = {x0 + (i % n) * cs, y0 + (i / n) * cs, cs, cs};
        if (s_ng.cell[i] == NG_FILL) epd_fill_rect((EpdRect){c.x + 2, c.y + 2, cs - 4, cs - 4}, 0x20, fb);
        else if (s_ng.cell[i] == NG_CROSS) draw_x(fb, c.x + cs / 2, c.y + cs / 2, cs / 5, 2, 0x60);
    }
    grid_lines(fb, x0, y0, cs, n, 5);
    ui_draw_button(fb, FUN_BTN_LEFT, "Tô ô", !s_ng.cross_mode);
    ui_draw_button(fb, FUN_BTN_RIGHT, "Đánh dấu trống", s_ng.cross_mode);
    ui_text_box(fb, (EpdRect){36, 870, 612, 64}, 18, "Số bên trái và trên đầu là độ dài các đoạn ô tô liền nhau theo thứ tự. Chạm lại để xóa.", EPD_DRAW_ALIGN_CENTER, false);
}
static app_redraw_t ng_tap_view(app_ctx_t *ctx, int x, int y, bool long_press) {
    if (long_press) return APP_REDRAW_NONE;
    if (s_ng_choose) {
        for (int i = 0; i < 3; ++i) if (ui_rect_hit((EpdRect){132, 280 + i * 150, 420, 96}, x, y)) {
            ng_generate(&s_ng, s_ng_sides[i], fun_seed());
            s_ng_have = true; s_ng_choose = false; ng_save();
            return APP_REDRAW_FULL;
        }
        if (s_ng_have && ui_rect_hit(FUN_BTN_CENTER, x, y)) { s_ng_choose = false; return APP_REDRAW_PAGE; }
        return APP_REDRAW_NONE;
    }
    if (fun_header_action_hit(x, y)) { ng_save(); s_ng_choose = true; return APP_REDRAW_PAGE; }
    if (ui_rect_hit(FUN_BTN_LEFT, x, y) || ui_rect_hit(FUN_BTN_RIGHT, x, y)) {
        uint8_t want = ui_rect_hit(FUN_BTN_RIGHT, x, y);
        if (want == s_ng.cross_mode) return APP_REDRAW_NONE;
        s_ng.cross_mode = want;
        return fun_repaint(ctx, (EpdRect){36, 160, 612, 900});
    }
    int cs = ng_cell(), x0 = ng_x0(), y0 = ng_y0();
    if (x < x0 || y < y0 || x >= x0 + cs * s_ng.n || y >= y0 + cs * s_ng.n) return APP_REDRAW_NONE;
    if (!ng_tap(&s_ng, (y - y0) / cs * s_ng.n + (x - x0) / cs)) return APP_REDRAW_NONE;
    if (s_ng.solved) ng_save();
    return fun_repaint(ctx, NG_AREA);
}
static bool ng_back(void) { if (!s_ng_choose || !s_ng_have) return false; s_ng_choose = false; return true; }
const fun_view_t fun_nonogram_view = {"Nonogram", ng_enter, ng_leave, ng_render, ng_tap_view, NULL, ng_back, NULL};

/* ================= Sea Battle ================= */
#define SB_BIG 48
#define SB_BX 102
#define SB_BY 214
#define SB_PLACE_CS 52
#define SB_PX 82
#define SB_PY 230
#define SB_SMALL 22
#define SB_SY 724
#define SB_AREA ((EpdRect){36, 160, 612, 800})
static sb_game_t s_sb;
static bool s_sb_bad;
static void sb_save(void) { fun_note_save(fun_store_save("seabattle", SEA_MAGIC, GAME_VERSION, &s_sb, sizeof(s_sb))); }
static void sb_enter(void) {
    s_sb_bad = false;
    if (!fun_store_load("seabattle", SEA_MAGIC, GAME_VERSION, &s_sb, sizeof(s_sb)) || !sb_valid(&s_sb)) sb_new(&s_sb, fun_seed());
}
static void sb_leave(void) { sb_save(); }
static void sb_cell(uint8_t *fb, const sb_board_t *b, int i, int x0, int y0, int cs, bool own, bool reveal) {
    EpdRect c = {x0 + (i % SB_N) * cs, y0 + (i / SB_N) * cs, cs, cs};
    bool sunk = sb_cell_sunk(b, i);
    if ((own || reveal) && b->ship[i] && !b->shot[i]) epd_fill_rect((EpdRect){c.x + 2, c.y + 2, cs - 4, cs - 4}, own ? 0xA8 : 0xD0, fb);
    if (b->shot[i] == SB_MISS) epd_fill_circle(c.x + cs / 2, c.y + cs / 2, cs > 30 ? 5 : 3, 0x40, fb);
    else if (b->shot[i] == SB_HIT) {
        epd_fill_rect((EpdRect){c.x + 1, c.y + 1, cs - 2, cs - 2}, sunk ? 0x00 : 0x60, fb);
        if (!sunk && cs > 30) draw_x(fb, c.x + cs / 2, c.y + cs / 2, cs / 4, 3, 0xFF);
    }
}
static void sb_frame(uint8_t *fb, int i, int x0, int y0, int cs) {
    if (i >= 0) ui_draw_control_frame(fb, (EpdRect){x0 + (i % SB_N) * cs - 2, y0 + (i / SB_N) * cs - 2, cs + 4, cs + 4}, 4, 0x30);
}
static void sb_render(uint8_t *fb) {
    fun_header(fb, "Bắn tàu", "Ván mới");
    char line[96];
    if (s_sb.phase == SB_PLACE) {
        snprintf(line, sizeof(line), "%s tàu dài %d (%d/5): chạm ô đầu tàu", s_sb_bad ? "Không đặt được ở đó. Đặt" : "Đặt",
                 sb_lengths[s_sb.me.placed], s_sb.me.placed + 1);
        ui_text_box(fb, (EpdRect){36, 164, 612, 36}, 20, line, EPD_DRAW_ALIGN_CENTER, false);
        for (int i = 0; i < SB_CELLS; ++i) sb_cell(fb, &s_sb.me, i, SB_PX, SB_PY, SB_PLACE_CS, true, false);
        grid_lines(fb, SB_PX, SB_PY, SB_PLACE_CS, SB_N, 0);
        ui_text_box(fb, (EpdRect){36, 780, 612, 64}, 18, "Tàu nằm từ ô chạm sang phải (ngang) hoặc xuống dưới (dọc). Các tàu không được chạm nhau, kể cả chéo.", EPD_DRAW_ALIGN_CENTER, false);
        ui_draw_button(fb, FUN_BTN_LEFT, s_sb.vert ? "Hướng: Dọc" : "Hướng: Ngang", false);
        ui_draw_button(fb, FUN_BTN_RIGHT, "Đặt ngẫu nhiên", false);
        return;
    }
    const char *state = s_sb.phase == SB_WON ? "Bạn thắng! Hạm đội máy đã chìm hết" : s_sb.phase == SB_LOST ? "Máy thắng. Bấm «Ván mới» để chơi lại" : "Chạm một ô trên bàn của máy để bắn";
    ui_text_box(fb, (EpdRect){36, 164, 612, 36}, 20, state, EPD_DRAW_ALIGN_CENTER, false);
    for (int i = 0; i < SB_CELLS; ++i) sb_cell(fb, &s_sb.cpu, i, SB_BX, SB_BY, SB_BIG, false, s_sb.phase == SB_LOST);
    grid_lines(fb, SB_BX, SB_BY, SB_BIG, SB_N, 0);
    sb_frame(fb, s_sb.last_me, SB_BX, SB_BY, SB_BIG);
    for (int i = 0; i < SB_CELLS; ++i) sb_cell(fb, &s_sb.me, i, SB_BX, SB_SY, SB_SMALL, true, false);
    grid_lines(fb, SB_BX, SB_SY, SB_SMALL, SB_N, 0);
    sb_frame(fb, s_sb.last_cpu, SB_BX, SB_SY, SB_SMALL);
    int tx = SB_BX + SB_N * SB_SMALL + 24;
    snprintf(line, sizeof(line), "Bàn của bạn (nhỏ)");
    ui_text_box(fb, (EpdRect){tx, SB_SY, 648 - tx, 34}, 20, line, EPD_DRAW_ALIGN_LEFT, false);
    snprintf(line, sizeof(line), "Tàu máy còn: %d/5", SB_FLEET - s_sb.cpu.sunk);
    ui_text_box(fb, (EpdRect){tx, SB_SY + 50, 648 - tx, 34}, 20, line, EPD_DRAW_ALIGN_LEFT, false);
    snprintf(line, sizeof(line), "Tàu bạn còn: %d/5", SB_FLEET - s_sb.me.sunk);
    ui_text_box(fb, (EpdRect){tx, SB_SY + 90, 648 - tx, 34}, 20, line, EPD_DRAW_ALIGN_LEFT, false);
    snprintf(line, sizeof(line), "Bạn bắn %u · máy %u", (unsigned)s_sb.shots, (unsigned)s_sb.cpu_shots);
    ui_text_box(fb, (EpdRect){tx, SB_SY + 130, 648 - tx, 34}, 20, line, EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){36, 960, 612, 34}, 18, "Chấm: trượt · ô xám có dấu x: trúng · ô đen: tàu chìm", EPD_DRAW_ALIGN_CENTER, false);
    if (s_sb.phase != SB_PLAY) ui_draw_button(fb, (EpdRect){180, 1004, 324, 84}, "Ván mới", false);
}
static app_redraw_t sb_tap(app_ctx_t *ctx, int x, int y, bool long_press) {
    if (long_press) return APP_REDRAW_NONE;
    if (fun_header_action_hit(x, y) || (s_sb.phase > SB_PLAY && ui_rect_hit((EpdRect){180, 1004, 324, 84}, x, y))) {
        sb_new(&s_sb, fun_seed()); s_sb_bad = false; sb_save();
        return APP_REDRAW_FULL;
    }
    if (s_sb.phase == SB_PLACE) {
        if (ui_rect_hit(FUN_BTN_LEFT, x, y)) { s_sb.vert ^= 1; return fun_repaint(ctx, FUN_BTN_LEFT); }
        if (ui_rect_hit(FUN_BTN_RIGHT, x, y)) { sb_random_me(&s_sb); sb_save(); return APP_REDRAW_FULL; }
        if (x < SB_PX || y < SB_PY || x >= SB_PX + SB_N * SB_PLACE_CS || y >= SB_PY + SB_N * SB_PLACE_CS) return APP_REDRAW_NONE;
        s_sb_bad = !sb_place_next(&s_sb, (x - SB_PX) / SB_PLACE_CS, (y - SB_PY) / SB_PLACE_CS);
        if (s_sb.phase == SB_PLAY) { sb_save(); return APP_REDRAW_FULL; }
        return fun_repaint(ctx, SB_AREA);
    }
    if (x < SB_BX || y < SB_BY || x >= SB_BX + SB_N * SB_BIG || y >= SB_BY + SB_N * SB_BIG) return APP_REDRAW_NONE;
    if (!sb_player_fire(&s_sb, (y - SB_BY) / SB_BIG * SB_N + (x - SB_BX) / SB_BIG)) return APP_REDRAW_NONE;
    if (s_sb.phase != SB_PLAY) { sb_save(); return APP_REDRAW_PAGE; }
    return fun_repaint(ctx, SB_AREA);
}
const fun_view_t fun_sea_view = {"Bắn tàu", sb_enter, sb_leave, sb_render, sb_tap, NULL, NULL, NULL};

/* ================= Tic Tac Toe ================= */
#define TT_CS 170
#define TT_X 87
#define TT_Y 240
#define TT_AREA ((EpdRect){36, 160, 612, 680})
static ttt_t s_tt;
static void tt_save(void) { fun_note_save(fun_store_save("tictactoe", TTT_MAGIC, GAME_VERSION, &s_tt, sizeof(s_tt))); }
static void tt_enter(void) { if (!fun_store_load("tictactoe", TTT_MAGIC, GAME_VERSION, &s_tt, sizeof(s_tt)) || !ttt_valid(&s_tt)) ttt_init(&s_tt, fun_seed()); }
static void tt_leave(void) { tt_save(); }
static void tt_render(uint8_t *fb) {
    fun_header(fb, "Cờ 3x3", "Ván mới");
    const char *state = s_tt.winner == TTT_HUMAN ? "Bạn thắng! Chạm bàn để chơi ván sau" : s_tt.winner == TTT_CPU ? "Máy thắng. Chạm bàn để chơi ván sau" :
                        s_tt.winner == TTT_DRAW ? "Hòa. Chạm bàn để chơi ván sau" : s_tt.starter == TTT_CPU && s_tt.moves == 1 ? "Máy đi trước. Lượt bạn (X)" : "Lượt bạn (X) · máy là O";
    ui_text_box(fb, (EpdRect){36, 164, 612, 36}, 20, state, EPD_DRAW_ALIGN_CENTER, false);
    for (int k = 1; k < 3; ++k) { hline(fb, TT_X, TT_Y + k * TT_CS, 3 * TT_CS, 6, 0x30); vline(fb, TT_X + k * TT_CS, TT_Y, 3 * TT_CS, 6, 0x30); }
    for (int i = 0; i < 9; ++i) {
        int cx = TT_X + (i % 3) * TT_CS + TT_CS / 2, cy = TT_Y + (i / 3) * TT_CS + TT_CS / 2;
        if (s_tt.b[i] == TTT_HUMAN) draw_x(fb, cx, cy, 48, 9, 0x00);
        else if (s_tt.b[i] == TTT_CPU) for (int r = 46; r <= 54; ++r) epd_draw_circle(cx, cy, r, 0x00, fb);
        if (i == s_tt.last) epd_fill_rect((EpdRect){cx - 20, cy + 66, 40, 6}, 0x80, fb);
    }
    char line[80];
    snprintf(line, sizeof(line), "Bạn %u · Máy %u · Hòa %u", (unsigned)s_tt.wins, (unsigned)s_tt.losses, (unsigned)s_tt.draws);
    ui_text_box(fb, (EpdRect){36, 780, 612, 40}, 24, line, EPD_DRAW_ALIGN_CENTER, false);
    ui_text_box(fb, (EpdRect){36, 870, 612, 64}, 18, "Ba quân thẳng hàng là thắng. Ai đi trước đổi lượt mỗi ván. Mức «Khó» không bao giờ thua.", EPD_DRAW_ALIGN_CENTER, false);
    ui_draw_button(fb, FUN_BTN_LEFT, "Dễ", !s_tt.hard);
    ui_draw_button(fb, FUN_BTN_RIGHT, "Khó", s_tt.hard);
}
static app_redraw_t tt_tap(app_ctx_t *ctx, int x, int y, bool long_press) {
    if (long_press) return APP_REDRAW_NONE;
    bool left = ui_rect_hit(FUN_BTN_LEFT, x, y), right = ui_rect_hit(FUN_BTN_RIGHT, x, y);
    if (left || right) {
        if (s_tt.hard == right) return APP_REDRAW_NONE;
        s_tt.hard = right; ttt_new(&s_tt); tt_save();
        return APP_REDRAW_FULL;
    }
    if (fun_header_action_hit(x, y)) { ttt_new(&s_tt); tt_save(); return APP_REDRAW_FULL; }
    if (x < TT_X || y < TT_Y || x >= TT_X + 3 * TT_CS || y >= TT_Y + 3 * TT_CS) return APP_REDRAW_NONE;
    if (s_tt.winner) { ttt_new(&s_tt); tt_save(); return fun_repaint(ctx, TT_AREA); }
    if (!ttt_play(&s_tt, (y - TT_Y) / TT_CS * 3 + (x - TT_X) / TT_CS)) return APP_REDRAW_NONE;
    if (s_tt.winner) tt_save();
    return fun_repaint(ctx, TT_AREA);
}
const fun_view_t fun_ttt_view = {"Cờ 3x3", tt_enter, tt_leave, tt_render, tt_tap, NULL, NULL, NULL};

/* ================= 2048 ================= */
#define G_CS 136
#define G_X 70
#define G_Y 216
#define G_AREA ((EpdRect){36, 160, 612, 610})
static g2048_t s_g;
static const EpdRect s_g_arrows[4] = {{36, 866, 200, 76}, {448, 866, 200, 76}, {242, 780, 200, 76}, {242, 866, 200, 76}};
static const char *const s_g_arrow_labels[4] = {"Trái", "Phải", "Lên", "Xuống"};
static void g_save(void) { fun_note_save(fun_store_save("g2048", G2048_MAGIC, GAME_VERSION, &s_g, sizeof(s_g))); }
static void g_enter(void) {
    if (!fun_store_load("g2048", G2048_MAGIC, GAME_VERSION, &s_g, sizeof(s_g)) || !g2048_valid(&s_g)) { memset(&s_g, 0, sizeof(s_g)); g2048_new(&s_g, fun_seed()); }
}
static void g_leave(void) { g_save(); }
static void g_render(uint8_t *fb) {
    fun_header(fb, "2048", NULL);
    char line[96];
    snprintf(line, sizeof(line), "%sĐiểm %lu · Kỷ lục %lu", s_g.over ? "Hết nước! " : s_g.won ? "Đã có 2048! " : "", (unsigned long)s_g.score, (unsigned long)s_g.best);
    ui_text_box(fb, (EpdRect){36, 164, 612, 36}, 20, line, EPD_DRAW_ALIGN_CENTER, false);
    static const uint8_t fills[18] = {0xF4, 0xE8, 0xD8, 0xC8, 0xB8, 0xA8, 0x98, 0x78, 0x60, 0x48, 0x30, 0x18, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00};
    epd_fill_rect((EpdRect){G_X, G_Y, 4 * G_CS, 4 * G_CS}, 0xB0, fb);
    for (int i = 0; i < 16; ++i) {
        EpdRect c = {G_X + (i % 4) * G_CS + 6, G_Y + (i / 4) * G_CS + 6, G_CS - 12, G_CS - 12};
        char t[12] = "";
        if (s_g.c[i]) snprintf(t, sizeof(t), "%lu", 1ul << s_g.c[i]);
        size_t len = strlen(t);
        fun_cell_text(fb, c, len <= 2 ? 56 : len == 3 ? 46 : len == 4 ? 38 : 30, t, fills[s_g.c[i]]);
    }
    for (int d = 0; d < 4; ++d) ui_draw_button(fb, s_g_arrows[d], s_g_arrow_labels[d], false);
    ui_draw_button(fb, FUN_BTN_LEFT, "Hoàn tác", false);
    ui_draw_button(fb, FUN_BTN_RIGHT, "Ván mới", false);
    ui_text_box(fb, (EpdRect){36, 1070, 612, 64}, 18, "Vuốt trên màn hình hoặc bấm nút hướng. Hai ô cùng số gộp lại. «Hoàn tác» lùi một nước.", EPD_DRAW_ALIGN_CENTER, false);
}
static app_redraw_t g_move(app_ctx_t *ctx, int dir) {
    if (!g2048_move(&s_g, dir)) return APP_REDRAW_NONE;
    if (s_g.over) g_save();
    return fun_repaint(ctx, G_AREA);
}
static app_redraw_t g_tap(app_ctx_t *ctx, int x, int y, bool long_press) {
    if (long_press) return APP_REDRAW_NONE;
    for (int d = 0; d < 4; ++d) if (ui_rect_hit(s_g_arrows[d], x, y)) return g_move(ctx, d);
    if (ui_rect_hit(FUN_BTN_LEFT, x, y)) return g2048_undo(&s_g) ? fun_repaint(ctx, G_AREA) : APP_REDRAW_NONE;
    if (ui_rect_hit(FUN_BTN_RIGHT, x, y)) { g2048_new(&s_g, fun_seed()); g_save(); return APP_REDRAW_FULL; }
    return APP_REDRAW_NONE;
}
const fun_view_t fun_2048_view = {"2048", g_enter, g_leave, g_render, g_tap, NULL, NULL, g_move};

/* ================= Dice ================= */
#define DI_FACE 170
#define DI_AREA ((EpdRect){36, 320, 612, 530})
static dice_t s_di;
static EpdRect di_count_btn(int k) { return (EpdRect){36 + k * 104, 230, 92, 80}; }
static void di_save(void) { fun_note_save(fun_store_save("dice", DICE_MAGIC, GAME_VERSION, &s_di, sizeof(s_di))); }
static void di_enter(void) {
    if (!fun_store_load("dice", DICE_MAGIC, GAME_VERSION, &s_di, sizeof(s_di)) || !dice_valid(&s_di)) dice_init(&s_di, fun_seed());
    s_di.rng ^= fun_seed();                       /* a restored save never replays the same rolls */
}
static void di_leave(void) { di_save(); }
static void di_face(uint8_t *fb, int x, int y, int v) {
    static const uint16_t pips[7] = {0, 0x010, 0x101, 0x111, 0x145, 0x155, 0x16D};   /* 3x3 bit grid, bit 0 = top left */
    EpdRect r = {x, y, DI_FACE, DI_FACE};
    ui_fill_round_rect(fb, r, 24, 0xFF);
    ui_draw_control_frame(fb, r, 24, 0x20);
    if (v < 1 || v > 6) { ui_text_box(fb, r, 56, "?", EPD_DRAW_ALIGN_CENTER, false); return; }
    for (int b = 0; b < 9; ++b) if (pips[v] >> b & 1) epd_fill_circle(x + DI_FACE / 2 + (b % 3 - 1) * 48, y + DI_FACE / 2 + (b / 3 - 1) * 48, 16, 0x10, fb);
}
static void di_render(uint8_t *fb) {
    fun_header(fb, "Xúc xắc", NULL);
    ui_text_box(fb, (EpdRect){36, 176, 612, 36}, 20, "Số viên xúc xắc", EPD_DRAW_ALIGN_CENTER, false);
    for (int k = 0; k < DICE_MAX; ++k) { char t[2] = {(char)('1' + k), 0}; ui_draw_button(fb, di_count_btn(k), t, s_di.count == k + 1); }
    int n = s_di.count, cols = n <= 3 ? n : 3, rows = n <= 3 ? 1 : 2;
    for (int i = 0; i < n; ++i) {
        int row = i / cols, in_row = row == rows - 1 ? n - row * cols : cols, col = i % cols;
        int x = (FUN_W - (in_row * DI_FACE + (in_row - 1) * 30)) / 2 + col * (DI_FACE + 30);
        di_face(fb, x, rows == 1 ? 440 : 350 + row * (DI_FACE + 30), s_di.rolled ? s_di.val[i] : 0);
    }
    char line[48];
    if (s_di.rolled) snprintf(line, sizeof(line), "Tổng: %u", (unsigned)s_di.total);
    else snprintf(line, sizeof(line), "Bấm «Lắc»");
    ui_text_box(fb, (EpdRect){36, 770, 612, 64}, 44, line, EPD_DRAW_ALIGN_CENTER, false);
    if (s_di.rolls) { snprintf(line, sizeof(line), "Đã lắc %u lần", (unsigned)s_di.rolls); ui_text_box(fb, (EpdRect){36, 880, 612, 34}, 18, line, EPD_DRAW_ALIGN_CENTER, false); }
    ui_draw_button(fb, FUN_BTN_CENTER, "Lắc", false);
}
static app_redraw_t di_tap(app_ctx_t *ctx, int x, int y, bool long_press) {
    if (long_press) return APP_REDRAW_NONE;
    for (int k = 0; k < DICE_MAX; ++k) if (ui_rect_hit(di_count_btn(k), x, y)) {
        if (!dice_set_count(&s_di, k + 1)) return APP_REDRAW_NONE;
        return fun_repaint(ctx, (EpdRect){36, 160, 612, 770});
    }
    if (ui_rect_hit(FUN_BTN_CENTER, x, y) || (y >= 330 && y < 760)) {
        dice_roll(&s_di);
        return fun_repaint(ctx, (EpdRect){36, 330, 612, 600});
    }
    return APP_REDRAW_NONE;
}
const fun_view_t fun_dice_view = {"Xúc xắc", di_enter, di_leave, di_render, di_tap, NULL, NULL, NULL};
