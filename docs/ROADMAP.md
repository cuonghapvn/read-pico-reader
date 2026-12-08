# Roadmap — lab-eink-reader

Personal Vietnamese firmware for Metalio E-Ink 4 Plus V1.5 (ESP32-S31), built on KiikoRead. Everything new is behind the `vi` profile (`--vi-profile`, on in `hq/build.sh`); the default build stays upstream-equivalent.
Feature reference: TSM Reader 1.0.18, see `docs/TSM-FEATURES.md` (full inventory with what we have). Research: holdings `docs/rnd/2026-12-06-eink-custom-firmware.md` (decision `rnd:eink-firmware:vi-profile` = a).

App slot budget: 5 MB OTA slot. vi app 4,092,528 B at wave 10a, 1,150,352 B free. Keep ≥ 600 KB free; TTS is the only planned item that could break this.

## Done (built and tested on the Mac, not yet on the device)

| Wave | Content | Commit |
|---|---|---|
| 0 | Fork KiikoRead S31 RC118, ESP-IDF v6.1, holdings wrappers, original flash backup (stock v2.0.81, 2026-12-06) | b734952 |
| 1 | `vi` profile: drop Hanzi UI font, pinyin dictionary, display-test image (−1,044,512 B) | 18a1479 |
| 2 | Noto Sans Latin+Vietnamese UI/reading font (93 KB), Vietnamese UI (`vi.json`), NFD→NFC in EPUB/TXT | ab12f5f |
| 3 | Full catalog (+173 strings), Telex keyboard, accent-insensitive search, NFC second-mark order | cff16c4 |
| sim | macOS simulator for metalio47 + vi (`sh hq/sim.sh`) | bfe7d63 |
| fix | Composite glyph packing (à rendered as lone grave); upstream PR wegooo-cell/read-pico-reader#146 | 0dfadf1 |
| 4 | OPDS "Thư viện trực tuyến": 4 presets (Mê Truyện cloud with Basic auth, Mê Truyện Mac LAN, Kho Sách tiếng Việt, Gutenberg), browse, search, download to shelf | f3f96e9, bbe5114 |
| 5a | "Tiện ích & Trò chơi": Pomodoro, habits, to-do, Sudoku, Minesweeper, Caro vs AI; saves on TF `/.readpico/fun/` | f8171a2 |
| 5b-1 | Games batch 2 on the hub (8 game tiles): Nonogram 5×5/8×8/10×10 (generated, line-logic solvable + unique), Sea Battle vs AI (hunt/target with parity), Tic Tac Toe "Cờ 3x3" (Dễ/Khó minimax), 2048 (swipe + arrow buttons, best score, undo), dice 1–6; logic `main/fun/`, test `tools/fun2_host_test.py` | f52a6a9 |
| 5b-2 | Fixes: Caro 2 players + "Đi lại" (16-move history in the save), Minesweeper hold-to-flag (`ms_press`), Pomodoro presets 25/5 + 50/10 + custom, seven-segment big digits, sessions today, end-of-phase vibration (S31 has no buzzer), habit month view (64-day history, last 7 days editable), **local time UTC+9 for the vi profile** in one place `main/app/local_time.h` (status bar, home clock/calendar, date editor, reading stats day, fun tools; RTC stays UTC), simulator seed `tools/simulator/seed_fun.py` + screenshots | 76ec5a2 |
| 6a | KOSync core in `main/kosync/` (KOReader partial-MD5 / filename doc id, `/users/auth`, `/syncs/progress` get/put, chapter + percent mapping; port of CrossPoint KOReaderSync, MIT), credentials in NVS `kosync_v1` (md5 key only), key sent only over https or http to private IPs, Settings → Mạng & giờ → "Đồng bộ KOReader" page; test `tools/kosync_host_test.py` | 94923be |
| 6b | KOSync in the reader: toolbar "Thêm" sheet → "Đồng bộ tiến độ" (pull, push when ahead, "Chuyển tới / Ở lại" dialog when another device is ahead), auto pull on open (≤ 15 s Wi-Fi) and push on close only when Wi-Fi is already up (toggle, default off, NVS `kosync_auto`); position = chapter + percent | 9d26ade |
| 6c | KOSync in-chapter position: `main/kosync/kosync_xpath.c` streams chapter XHTML (~14 KB fixed) to build/resolve `/body/DocFragment[N]/body/.../text().k`, any failure falls back to chapter + percent; TXT stays percent-only until a real KOReader .txt xpointer sample exists; simulator `fake_kosync_server.py` + `seed_kosync.py` (demo account) | 363ea71 |
| 7a | Notes + quotes (vi profile): `main/notes/` store (`notes.bin`, `quotes.bin` on TF `/.readpico/notes/`, 200 items each, note 2047 B, quote 1023 B, checksum + `.bak`), reader toolbar "Trích" = sentence picker (upstream has no text selection), hub tile "Ghi chú" (tabs Ghi chú / Trích dẫn, Telex editor, delete confirm, "Mở sách" jump); test `tools/notes_host_test.py` | b8835c9 |
| 7b | Pin to the lock screen: lock style 4 "Ghi chú ghim" (5th card on Settings › Kiểu màn hình khóa, cards now 110 px), `lock_note.c` draws the pinned note or quote (author · title · chapter) large in a frame, 46→26 px by length, placeholder card when nothing is pinned; notes detail button "Ghim lên màn khóa" / "Bỏ ghim" (one pinned item over both lists, `note_pin_*` in `notes_store.c`; one-item copy `pinned.bin` so sleep reads one small file, no card scan); sentence-picker rows centred vertically; tests in `tools/notes_host_test.py` | 92b2f94 |
| 9b | Paper-edge page frame (toggle on Giao diện & bàn phím, default off): when on, `ui_reader_body` uses a fixed sheet y 164–1042 (`UI_READER_FRAME_TOP/BOTTOM`) with 18 px side insets in every mode, so no line is cut by chrome or the frame; thin border + folded corner drawn by `draw_page_frame()`; off = layout unchanged; screenshots for waves 8–9 | 87c0196 |
| 10a | Own OTA channel, code only: signed manifest (ECDSA P-256) + private R2/Worker channel (`infra/ota-worker/`, not deployed), device client in `main/ota_vi/` + vi branch of `ota_online.c` (Bearer token, 8 retries with backoff, SHA-256 + size check before boot switch, build number from `hq/build.sh`), page Cập nhật hệ thống (build, channel line, Nhập kênh from `/.readpico/ota.txt`), `hq/ota_keygen.sh`, `hq/ota_publish.sh`, test `tools/ota_vi_host_test.py` | ebecc46 |
| 9 | Small UI items (frame: see 9b): lunar date "12/10 ÂL" on the status bar (`main/app/lunar_vi.c`, Hồ Ngọc Đức method with UTC+7 new moons, solar date taken in local UTC+9; full text "ngày … tháng … năm Ất Tỵ" shown on the new page), show/hide battery %, Telex auto-capitalise (`vi_autocap_wanted`, one-shot shift, normal fields only, shift tap cancels), new page Cài đặt › Kết nối & thời gian › "Giao diện & bàn phím" (`apps/app_vi_prefs.c`, prefs byte `vi_prefs` in NVS, `vi_prefs.c`). Tests `tools/lunar_host_test.py` (44k days vs an independent reference, Tết 2020–2029, leap months 2020/2023/2025/2028, tz 7 vs 9), telex cases in `vi_telex_host_test.py` | c57c0b8 |
| 8 | Reading habits: hub tile "Chuỗi đọc" (`apps/app_fun_streak.c`), also a button "Chuỗi ngày đọc và mục tiêu" on the reader sheet Thống kê › 30 ngày. Tab "Chuỗi": current + record streak, this week in minutes (CN..T7, Sunday first like the home calendar), month calendar with counting days filled and < > for older months, minute threshold 1/5/10/15/30 (default 5). Tab "Mục tiêu": today against the daily goal, goal choices 10/20/30/45/60 (default 20 under the vi profile), 24-week heat map in 4 greys. Upstream keeps only a 32-day ring in NVS (`reading_ms`), too short for a record or 24 weeks, so `main/fun/streak.c` keeps its own per-day seconds for 6 years on TF `/.readpico/stats/days.bin` (+ `.bak`, FNV frame), fed from `book_ticket_record()` and merged with the ring by max (a lost write is repaired for 32 days). The goal is upstream home goal (home ring), one goal not two. Test `tools/streak_host_test.py`, simulator seed `tools/simulator/seed_streak.py` | bbe3601 |

## Next

Estimates: app size added / effort in agent sessions. Order is the recommended order; owner picks.

| Wave | Content | Size | Effort | Status |
|---|---|---|---|---|
| D | **First device flash** ("Cài mới toàn phần"), owner checks waves 1–5b-2 on the device (checklist below) | — | owner | todo |
| 6d | Leftovers: compile the default (non-vi) build once (owner runs `build_firmware.py`, hook blocks agents), TXT xpointer from a real KOReader sample, move XHTML streaming off the UI thread if the device shows lag | — | small | todo |
| 10b | Deploy the Worker + R2 bucket + first signed publish (steps in `infra/ota-worker/README.md`), then first on-device OTA test. Done 08/12: signing key + token in `~/.config/lab-eink-reader/`, R2 bucket `lab-eink-ota`, Worker live at `https://ota-eink.cuongn.com` (401 without/wrong token, 404 with token until first publish), `ota.txt` ready. First release published 08/12: build 2612071736 (0.3.3-rc118 vi), downloaded back through the Worker, sha256 + signature verified on the Mac. Left: on-device test (wave D) | 0 | small | doing |
| 11 | Lock screen: name plate / sign style (Đang họp, Đi vắng, Không làm phiền, custom text; portrait/landscape; 4 frames) + QR business card on the back of the ID card | small | 1 | todo |
| 12 | Home style "Đơn giản" (TSM default): big cover of the current book, today's minutes + streak, shortcuts, pinned quote | medium | 1–2 | todo |
| 13 | "Chữ to" switch: larger text on Ghi chú, Việc cần làm, Cài đặt, OPDS, Thẻ ID | medium | 1–2 | todo |
| 14 | Orange key (bottom left): long press = Home from any screen, short press unchanged | small | 1 | todo |

## Parked (owner decision 2026-12-06/07)

| Item | Why parked |
|---|---|
| TTS read-aloud (vtts, 3 voices, 0.8–1.6×) | Heaviest item: engine + PSRAM, audio path, may need a bigger app partition (owner approval). Voices CC BY-NC (personal use only) |
| XTC/XTCH comics | No official spec; low priority |
| Weather (Open-Meteo) | Low value |
| Virtual rabbit | Low value |
| exFAT cards | Touches upstream's tuned TF mount path; risk over value |
| App store (install/remove apps) | Needs a dynamic app format; out of scope for now |

## Device checklist (wave D)

- Flash: "Cài mới toàn phần" first time (partition table differs from stock); bootloader is updated (`--s31-early-power-key`). Rollback: stock image in `~/Project/metalio-backup/2026-12-06/`.
- Waves 1–3: UI in Vietnamese, tone marks correct in an NFD/NFC EPUB (incl. "à"), calendar CN/T2–T7 fit, Telex "Tieengs Vieetj", search "tieng viet" finds "Tiếng Việt", no Hanzi boxes in Settings/Files/Shelf, CJK text shows boxes without crashing.
- Wave 4: saved Wi-Fi, Kho Sách browse + search + download + "Đọc ngay", book on the shelf, Mê Truyện login, cancel during download, lock during download.
- Wave 5a: each game, Pomodoro across auto-lock and wake, reboot keeps habits/to-do/saved games, partial refresh leaves no ghosting, 16×16 Minesweeper cells tappable.
- Wave 5b-1: 2048 swipes on the board do not trigger back (back = header arrow or key), Nonogram 10×10 cells (45 px) tappable, Sea Battle 52 px placement cells, the 8-tile hub has no overlap, each new game saved and resumed.
- Wave 5b-2: status-bar clock and home calendar show Japan time (UTC+9); Settings date editor says "Giờ Nhật Bản · UTC+9" and saving a time keeps the right clock; Pomodoro end vibrates once when "Rung khi chạm" is on and the page is open; Caro "Đi lại" and 2 players; habit month view.
- Wave 6a: Settings → Mạng & giờ → Đồng bộ KOReader, log in with a real sync.koreader.rocks account, "Kiểm tra đăng nhập" ok/fail, password masked, reboot keeps account. Wave 6b: read on Kindle KOReader, then Thêm → Đồng bộ tiến độ on the Metalio offers "Chuyển tới"; auto sync on close with Wi-Fi on.
- Wave 7a/7b: reader toolbar Trích → pick sentences → save → Ghi chú › Trích dẫn, "Mở sách" jumps back, one-line picker rows centred; Ghi chú: Telex typing, edit, delete; pin a note then a quote (the first unpins), Settings › Kiểu màn hình khóa › Ghi chú ghim, power-key lock shows the pinned text (long note ends with …), unpin shows the placeholder, lock with a PIN still shows the pinned text behind the keypad, reboot keeps the pin.
- Wave 8: reading a few minutes then Tiện ích › Chuỗi đọc shows today's minutes and the streak; the goal chip changes the home ring too; across 00:00 Japan time a session splits into two days; reboot keeps history (TF `.readpico/stats/days.bin`), without a TF card history is rebuilt only for 32 days; reader Thống kê › 30 ngày › "Chuỗi ngày đọc và mục tiêu" opens the screen and Back returns to the book; month < > and threshold chips respond; heat map readable on the panel (4 greys distinct).
- Wave 9: Settings › Kết nối & thời gian › Giao diện & bàn phím: lunar date appears beside the clock (check it does not touch the centred signature), % pin off leaves the battery icon, Tự viết hoa: first letter of an empty note/search is upper case, after ". " too, shift tap cancels, no capital in Wi-Fi password / OPDS URL; Tết 17/02/2026 shows "1/1 ÂL".
- Wave 9b: turn on "Viền trang giấy khi đọc", open (or return to) a book: thin border with a folded corner at the bottom right, text 18 px narrower on each side and the page count changes, chapter/percent line and toolbar not covered, fullscreen and immersive modes both look right, text never touches the border; turn it off: layout identical to before (same page numbers); the first line under the header must not show half a line; check the border contrast on the panel (grey 0x60).
- Known wording to review: "Chế độ ít bóng ma", "Ghép đôi", "Máy gửi/Máy nhận", "Lấy bìa sách", "Đầu sách", "Kệ sách", "Đèn nền", "Nhiệt màu", "Dòng dẫn đọc", "Cân bằng DC", "Nạp BOOT".
- Wave 10a (after 10b deploy): Nhập kênh from a TF `ota.txt` shows "Kênh: <host>"; Kiểm tra cập nhật with the right token says Đã mới nhất / Có bản + notes; a wrong token says the server refused the token; Wi-Fi just switched on still succeeds (retries); download shows the bar, reboot lands on the new build and the old slot is the rollback; a manifest edited by hand is refused (signature).
