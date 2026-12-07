/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 7a: quote picker inside the reader (included by app_book.c under KIIKO_VI_PROFILE only).
 * Upstream has no text selection (the reader draws pages from the layout without glyph hit-testing; the only "excerpt"
 * is the automatic lock-screen sentence of book_excerpt.c), so the unit of selection is a sentence of the current page:
 * toolbar "Trích" -> sheet READER_PANEL_QUOTE listing the page's sentences -> tap one, tap another to take the whole
 * stretch between them -> "Lưu trích dẫn" appends it to /sdcard/.readpico/notes/quotes.bin (main/notes/notes_store.c) with
 * title, author (EPUB metadata cache), chapter name, chapter + byte offset and date. The Notes app (app_fun_notes.c) reads
 * the same file; "Mở sách" there jumps back to chapter + offset. Quotes up to QUOTE_TEXT_MAX bytes (1023).
 */
#define QP_TOP 330
#define QP_ROWS 6
#define QP_MAX 40
#define QP_ROW(i) ((EpdRect){36, QP_TOP + 136 + (i) * 88, 612, 82})

static text_span_t s_qp_sp[QP_MAX];          /* sentences of the page, offsets into s_text */
static int s_qp_n, s_qp_page, s_qp_a, s_qp_b;
static char s_qp_msg[72];
extern int64_t fun_now(void);

static app_redraw_t quote_close(void) {
    s_reader_panel = READER_PANEL_NONE;
    invalidate_prep();
    return APP_REDRAW_PAGE;
}
static app_redraw_t quote_open(app_ctx_t *ctx) {
    size_t p0 = reader_page_offset(s_page);
    size_t p1 = s_page + 1 < book_layout_page_count() ? book_layout_page_start_offset(s_page + 1) : s_text_len;
    if (p1 > s_text_len) p1 = s_text_len;
    s_qp_n = 0; s_qp_page = 0; s_qp_a = s_qp_b = -1; s_qp_msg[0] = 0;
    if (s_text && p0 < p1) {
        s_qp_n = quote_split(s_text + p0, p1 - p0, s_qp_sp, QP_MAX);
        for (int i = 0; i < s_qp_n; ++i) { s_qp_sp[i].start += (uint32_t)p0; s_qp_sp[i].end += (uint32_t)p0; }
    }
    if (!s_qp_n) snprintf(s_qp_msg, sizeof(s_qp_msg), "Trang này chưa có câu nào để trích");
    return rc_open(ctx, READER_PANEL_QUOTE);
}
static int qp_pages(void) { int p = (s_qp_n + QP_ROWS - 1) / QP_ROWS; return p ? p : 1; }
static int qp_width(const char *s, size_t len, void *ctx) {
    char b[256]; (void)ctx;
    if (len > sizeof(b) - 1) len = sizeof(b) - 1;
    memcpy(b, s, len); b[len] = 0;
    return ui_text_fixed_width_px(ui_text_effective_px(22), b);
}
/// Selected stretch, U+FFFC (inline image) removed. Returns the byte length, or 0 with nothing selected.
static size_t qp_selection(char *out, size_t cap) {
    if (s_qp_a < 0) return 0;
    int a = s_qp_a < s_qp_b ? s_qp_a : s_qp_b, b = s_qp_a < s_qp_b ? s_qp_b : s_qp_a;
    size_t n = 0;
    for (size_t i = s_qp_sp[a].start; i < s_qp_sp[b].end; ++i) {
        if (i + 2 < s_qp_sp[b].end && (uint8_t)s_text[i] == 0xEF && (uint8_t)s_text[i + 1] == 0xBF && (uint8_t)s_text[i + 2] == 0xBC) { i += 2; continue; }
        if (n + 1 >= cap) return cap;                       /* too long: caller sees n >= cap */
        out[n++] = s_text[i];
    }
    out[n] = 0;
    return n;
}
static void quote_draw(uint8_t *fb) {
    draw_sheet(fb, QP_TOP, "Trích dẫn");
    ui_text_box(fb, (EpdRect){36, QP_TOP + 96, 612, 34}, 20, "Chạm một câu, chạm câu khác để chọn cả đoạn", EPD_DRAW_ALIGN_CENTER, false);
    int lo = s_qp_a < s_qp_b ? s_qp_a : s_qp_b, hi = s_qp_a < s_qp_b ? s_qp_b : s_qp_a;
    for (int i = 0; i < QP_ROWS; ++i) {
        int k = s_qp_page * QP_ROWS + i;
        if (k >= s_qp_n) break;
        EpdRect r = QP_ROW(i);
        bool on = s_qp_a >= 0 && k >= lo && k <= hi;
        ui_fill_round_rect(fb, r, 14, on ? UI_GRAY_BLACK : UI_GRAY_WHITE);
        ui_draw_control_frame(fb, r, 14, 0x58);
        const char *t = s_text + s_qp_sp[k].start;
        text_span_t ln[3];
        int n = text_wrap(t, s_qp_sp[k].end - s_qp_sp[k].start, 570, qp_width, NULL, ln, 3);
        const int shown = n < 2 ? n : 2, top = r.y + (r.height - shown * 36) / 2;     /* centred vertically (7b) */
        for (int j = 0; j < shown; ++j) {
            char b[260]; size_t len = ln[j].end - ln[j].start;
            if (len > sizeof(b) - 5) len = sizeof(b) - 5;
            memcpy(b, t + ln[j].start, len); b[len] = 0;
            if (j == 1 && n > 2) strcat(b, "…");
            ui_text_box(fb, (EpdRect){r.x + 20, top + j * 36, r.width - 40, 36}, 22, b, EPD_DRAW_ALIGN_LEFT, on);
        }
    }
    if (qp_pages() > 1) {
        char label[16]; snprintf(label, sizeof(label), "%d/%d", s_qp_page + 1, qp_pages());
        ui_pager_draw_at(fb, label, s_qp_page, qp_pages(), false, -1, QP_TOP + 136 + QP_ROWS * 88 + 2);
    }
    char sel[QUOTE_TEXT_MAX + 2], line[72] = "";
    size_t len = qp_selection(sel, sizeof(sel));
    bool too_long = len > QUOTE_TEXT_MAX;
    if (s_qp_msg[0]) snprintf(line, sizeof(line), "%s", s_qp_msg);
    else if (too_long) snprintf(line, sizeof(line), "Quá dài (tối đa %d byte), bỏ bớt câu", QUOTE_TEXT_MAX);
    else if (len) snprintf(line, sizeof(line), "Đã chọn %d câu · %u byte", hi - lo + 1, (unsigned)len);
    ui_text_box(fb, (EpdRect){36, 1096, 612, 36}, 21, line, EPD_DRAW_ALIGN_CENTER, false);
    ui_draw_button(fb, (EpdRect){36, 1141, 300, 58}, "Lưu trích dẫn", len > 0 && !too_long);
    ui_draw_button(fb, (EpdRect){348, 1141, 300, 58}, "Đóng", false);
}
static void quote_save(void) {
    char text[QUOTE_TEXT_MAX + 2];
    size_t len = qp_selection(text, sizeof(text));
    if (!len || len > QUOTE_TEXT_MAX) return;
    char title[128] = "", author[128] = "", chap[128] = "";
    if (book_kind() == BOOK_KIND_EPUB) (void)book_epub_metadata_cached(s_path, title, sizeof(title), author, sizeof(author));
    if (!title[0]) copy_text(title, sizeof(title), s_book_title[0] ? s_book_title : s_title);
    reader_current_chapter(chap, sizeof(chap));
    int a = s_qp_a < s_qp_b ? s_qp_a : s_qp_b;
    note_list_t list;
    bool damaged = false;
    note_list_init(&list, NOTES_KIND_QUOTE);
    (void)note_list_load_ex(&list, NOTES_DIR, "quotes", &damaged);
    note_add_t r = note_list_add(&list, text, title, author, chap, s_path, (uint32_t)s_chapter,
                                 (uint32_t)(s_part_base + s_qp_sp[a].start), fun_now());
    if (r == NOTE_ADD_OK) {
        if (damaged) note_list_set_aside(NOTES_DIR, "quotes");     /* keep the unreadable file as .bad */
        snprintf(s_qp_msg, sizeof(s_qp_msg), note_list_save(&list, NOTES_DIR, "quotes") ? "Đã lưu vào Ghi chú › Trích dẫn" : "Không lưu được vào thẻ nhớ");
    } else snprintf(s_qp_msg, sizeof(s_qp_msg), r == NOTE_ADD_DUP ? "Trích dẫn này đã có" : r == NOTE_ADD_FULL ? "Sổ đã đủ 200 trích dẫn, hãy xóa bớt" : "Không lưu được trích dẫn");
    note_list_free(&list);
    s_qp_a = s_qp_b = -1;
}
static app_redraw_t quote_panel_action(app_ctx_t *ctx, int x, int y) {
    (void)ctx;
    if (y < QP_TOP || ui_rect_hit((EpdRect){348, 1141, 300, 58}, x, y)) return quote_close();
    if (ui_rect_hit((EpdRect){36, 1141, 300, 58}, x, y)) { quote_save(); return APP_REDRAW_PAGE; }
    int np = qp_pages();
    int target = np > 1 ? ui_pager_target(ui_pager_hit_at(x, y, QP_TOP + 136 + QP_ROWS * 88 + 2), s_qp_page, np) : -1;
    if (target >= 0 && target != s_qp_page) { s_qp_page = target; return APP_REDRAW_PAGE; }
    for (int i = 0; i < QP_ROWS; ++i) {
        int k = s_qp_page * QP_ROWS + i;
        if (k >= s_qp_n || !ui_rect_hit(QP_ROW(i), x, y)) continue;
        s_qp_msg[0] = 0;
        if (s_qp_a < 0 || s_qp_a != s_qp_b) s_qp_a = s_qp_b = k;     /* first tap, or a stretch is chosen: start again */
        else if (k != s_qp_a) s_qp_b = k;                            /* second tap: the stretch between */
        return APP_REDRAW_PAGE;
    }
    return APP_REDRAW_NONE;
}
