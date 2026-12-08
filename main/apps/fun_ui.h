/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 5a: internal contract of the "Tiện ích & Trò chơi" page (app_fun.c). The page owns the hub, the
 * shared keyboard editor and navigation; each tool/game is a fun_view_t in app_fun_tools.c / app_fun_games.c.
 * Drawing rules: render() paints the whole view (pure, no saves); input handlers change state, save, and return
 * fun_repaint(ctx, rect) for a partial refresh of the cells that changed, or APP_REDRAW_PAGE/FULL.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "app.h"

typedef struct {
    const char *title;
    void (*enter)(void);                                             /* load the save (once per page visit) */
    void (*leave)(void);                                             /* save; also before lock and on TF loss */
    void (*render)(uint8_t *fb);
    app_redraw_t (*tap)(app_ctx_t *ctx, int x, int y, bool long_press);  /* header back is handled by app_fun.c */
    app_redraw_t (*tick)(app_ctx_t *ctx);                            /* optional */
    bool (*back)(void);                                              /* optional: close a sub-view, true = handled */
    app_redraw_t (*swipe)(app_ctx_t *ctx, int dir);                  /* optional (5b-1): 0 left 1 right 2 up 3 down, below the header */
} fun_view_t;

extern const fun_view_t fun_pomodoro_view, fun_habit_view, fun_todo_view;
extern const fun_view_t fun_sudoku_view, fun_mines_view, fun_caro_view;
extern const fun_view_t fun_nonogram_view, fun_sea_view, fun_ttt_view, fun_2048_view, fun_dice_view;  /* wave 5b-1 */
extern const fun_view_t fun_notes_view;                                                            /* wave 7a */
extern const fun_view_t fun_weather_view;                                                          /* wave 19 */
extern const fun_view_t fun_dict_view;                                                             /* wave 20: "Tra từ", opened from the Ghi chú header */
/// Wave 20: switch to another view of the page; Back returns to the view that opened it.
void fun_open_view(const fun_view_t *v);
extern const fun_view_t fun_streak_view;                                                         /* wave 8 */
/// Wave 8: the next entry of the page opens the streak view directly (tab 0 = Chuỗi, 1 = Mục tiêu); Back then leaves the page.
void app_fun_open_streak(int tab);
/// Wave 12: the next entry of the page opens Ghi chú directly (home shortcut); Back leaves the page.
void app_fun_open_notes(void);
/// Wave 22: the next entry of the page opens the keyboard editor directly (Home "Tự chọn"); Done or Back returns to Home.
void app_fun_open_edit(const char *title, const char *hint, size_t cap, const char *initial, void (*commit)(const char *));

#define FUN_EDIT_MAX 640
#define FUN_W 684
#define FUN_BTN_LEFT ((EpdRect){36, 976, 288, 84})
#define FUN_BTN_RIGHT ((EpdRect){360, 976, 288, 84})
#define FUN_BTN_CENTER ((EpdRect){180, 976, 324, 84})
#define FUN_PAGER_TOP 852

/* shared helpers (app_fun.c) */
void fun_header(uint8_t *fb, const char *title, const char *action);
void fun_card(uint8_t *fb, EpdRect r);
void fun_fit(char *out, size_t cap, const char *in, size_t max_bytes);
/// Centered text in a rect with an explicit gray fill (0xFF white .. 0x00 black), white text on dark fills.
void fun_cell_text(uint8_t *fb, EpdRect r, int px, const char *text, uint8_t fill);
/// Wall clock (epoch seconds) from the RTC; < 1704067200 means the date is not set.
int64_t fun_now(void);
/// Local day number with the firmware's UTC+8 convention, or INT32_MIN when the clock is not set.
int32_t fun_today(void);
/// Re-render the current view into ctx->fb and push only `area`.
app_redraw_t fun_repaint(app_ctx_t *ctx, EpdRect area);
/// Open the keyboard editor; `commit` gets the trimmed text when the user taps "Xong" (never called on cancel).
void fun_edit_open(const char *title, const char *hint, size_t cap, void (*commit)(const char *text));
/// Same with starting text (at most cap-1 bytes kept); the shared buffer holds FUN_EDIT_MAX bytes (wave 7a notes).
void fun_edit_open_with(const char *title, const char *hint, size_t cap, const char *initial, void (*commit)(const char *text));
/// Wave 14 (orange key long press): true while the keyboard editor is open / save its text as "Xong" would (even with unconfirmed Pinyin) and close it.
bool app_fun_editing(void);
bool app_fun_save_draft(void);
/// Seed for a new game (clock + timer).
uint32_t fun_seed(void);
/// Button header action rectangle test (top right).
bool fun_header_action_hit(int x, int y);
/// Small message line used by views for save errors ("Không lưu được vào thẻ nhớ").
void fun_note_save(bool ok);
void app_fun_streak_start_tab(int tab);
