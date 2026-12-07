/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 7b: lock-screen "Ghi chú ghim", see lock_note.h. */
#include "lock_note.h"
#include <stdio.h>
#include <string.h>
#include "notes_store.h"
#include "notes_text.h"
#include "ui_kit.h"

#define FRAME ((EpdRect){30, 54, 624, 1108})
#define BODY_X 66
#define BODY_W 552
#define BODY_TOP 190
#define BODY_BOTTOM 960          /* footer (book, author, chapter) starts below */
#define MAX_LINES 40

static int width_px(const char *s, size_t len, void *ctx) {
    char b[300];
    if (len > sizeof(b) - 1) len = sizeof(b) - 1;
    memcpy(b, s, len); b[len] = 0;
    return ui_text_fixed_width_px(*(const int *)ctx, b);
}
static void line_out(uint8_t *fb, int y, int px, int pitch, const char *s, size_t len, bool more, enum EpdFontFlags align) {
    char b[300];
    if (len > sizeof(b) - 5) { len = sizeof(b) - 5; while (len && ((unsigned char)s[len] & 0xC0) == 0x80) --len; }
    memcpy(b, s, len); b[len] = 0;
    if (more) strcat(b, "…");
    ui_text_box(fb, (EpdRect){BODY_X, y, BODY_W, pitch}, px, b, align, false);
}
static void frame(uint8_t *fb, const char *head) {
    ui_fill_rect_fast((EpdRect){0, 0, 684, 1216}, UI_GRAY_WHITE, fb);
    ui_draw_control_frame(fb, FRAME, 28, UI_GRAY_BLACK);
    ui_draw_control_frame(fb, ui_inset_rect(FRAME, 10), 22, 0x70);
    ui_text_box(fb, (EpdRect){BODY_X, 96, BODY_W, 44}, 28, head, EPD_DRAW_ALIGN_CENTER, false);
    ui_hairline(fb, 158, BODY_X, BODY_W, UI_GRAY_BLACK);
}

bool lock_note_draw(uint8_t *fb) {
    note_list_t l;
    note_list_init(&l, NOTES_KIND_NOTE);
    const bool ok = note_list_load(&l, NOTES_DIR, NOTE_PINNED_NAME) && l.count > 0;
    if (!ok) {
        frame(fb, "Ghi chú ghim");
        ui_text_box(fb, (EpdRect){BODY_X, 520, BODY_W, 50}, 30, "Chưa ghim ghi chú nào", EPD_DRAW_ALIGN_CENTER, false);
        ui_text_box(fb, (EpdRect){BODY_X, 590, BODY_W, 36}, 22, "Mở Ghi chú, chọn một mục", EPD_DRAW_ALIGN_CENTER, false);
        ui_text_box(fb, (EpdRect){BODY_X, 628, BODY_W, 36}, 22, "rồi bấm «Ghim lên màn khóa»", EPD_DRAW_ALIGN_CENTER, false);
        note_list_free(&l);
        return true;
    }
    const note_item_t *it = l.items[0];
    const bool quote = it->title[0] != 0;
    frame(fb, quote ? "Trích dẫn" : "Ghi chú");
    /* biggest size whose wrapped text fits the body; the smallest size cuts with an ellipsis */
    static const int SIZES[] = {46, 40, 34, 30, 26};
    text_span_t sp[MAX_LINES];
    int px = SIZES[4], n = 0, pitch = 0;
    bool more = false;
    for (unsigned s = 0; s < sizeof(SIZES) / sizeof(SIZES[0]); ++s) {
        px = SIZES[s];
        int eff = ui_text_effective_px(px);
        pitch = eff * 14 / 10;
        int fit = (BODY_BOTTOM - BODY_TOP) / pitch;
        if (fit > MAX_LINES) fit = MAX_LINES;
        n = text_wrap(it->text, strlen(it->text), BODY_W, width_px, &eff, sp, MAX_LINES);
        more = n >= MAX_LINES;
        if (n <= fit && !more) break;
        if (s == sizeof(SIZES) / sizeof(SIZES[0]) - 1) { n = fit; more = true; }
    }
    pitch = ui_text_effective_px(px) * 14 / 10;
    int y = BODY_TOP + ((BODY_BOTTOM - BODY_TOP) - n * pitch) / 2;      /* short text sits in the middle of the body */
    if (y < BODY_TOP) y = BODY_TOP;
    const enum EpdFontFlags align = n <= 6 ? EPD_DRAW_ALIGN_CENTER : EPD_DRAW_ALIGN_LEFT;
    for (int i = 0; i < n; ++i)
        line_out(fb, y + i * pitch, px, pitch, it->text + sp[i].start, sp[i].end - sp[i].start, more && i == n - 1, align);
    if (quote) {
        ui_hairline(fb, 986, BODY_X, BODY_W, 0x70);
        char meta[200];
        int fy = 1004;
        snprintf(meta, sizeof(meta), "%s%s%s", it->author, it->author[0] ? " · " : "", it->title);
        ui_text_box(fb, (EpdRect){BODY_X, fy, BODY_W, 38}, 26, meta, EPD_DRAW_ALIGN_CENTER, false); fy += 44;
        if (it->chap[0]) ui_text_box(fb, (EpdRect){BODY_X, fy, BODY_W, 32}, 22, it->chap, EPD_DRAW_ALIGN_CENTER, false);
    }
    note_list_free(&l);
    return true;
}
