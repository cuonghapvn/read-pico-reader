# Metalio E-Ink 4 Plus firmware (lab) — instructions for AI

Language: instructions in this repo are English. Always reply to the user (anh Cường) and write every report, proposal (ĐỀ XUẤT) and handoff block in Vietnamese; address him as "anh". Identifiers, file names, code and commit messages are English. Keep the handoff keywords verbatim: Trạng thái, XONG, ĐẠT, ĐỀ XUẤT.

## Overview

Personal fork of KiikoRead (`https://github.com/wegooo-cell/read-pico-reader`), the e-paper reader firmware, built for the owner's **Metalio E-Ink 4 Plus V1.5** (ESP32-S31, RISC-V, 16 MB flash, 16 MB PSRAM). Goal: add the owner's own features (Vietnamese UI, reading features) on top of upstream. Reference product: TSM Reader (`https://anhnm.github.io/tsm-reader/`), itself a KiikoRead customization.

- Company: holdings (Cuong Holdings), lab. Manifest: `company.json`.
- Production: none. Only the owner's device, flashed by hand over USB.
- Stack: ESP-IDF v6.1 (C), board `metalio47`; SDK at `~/esp/esp-idf-v6.1` (dedicated copy: the build script patches the SDK).
- License: upstream code up to rc93 is Apache-2.0; newer marked material is `licenses/kiikoread-Personal-Study-1.0.txt` (personal study, **no commercial use**). Third-party parts keep their licenses (`THIRD_PARTY_NOTICES.md`). Never sell, distribute paid installs or bundle builds.

## Structure

```text
main/, components/     shared reader/UI source (upstream)
boards/metalio47/      S31 hardware backend, sdkconfig.defaults, partitions.csv (upstream)
tools/                 upstream build + host tests (build_firmware.py, *_host_test.py)
flash/                 upstream web flasher (esptool-js)
hq/                    holdings wrappers: check.py (test, health), build.sh (S31 release build)
docs/ROADMAP.md        our roadmap
docs/BOARDS.md         upstream board matrix, offsets (bootloader 0x2000 on S31)
build/                 build output (not in git); packages in build/boards/packages/
```

Source of truth for hardware parameters (waveforms, VCOM, pins, partitions): `boards/metalio47/` as upstream ships it.

## Commands

Run from the repo root. Must match `commands` in `company.json`.

- `python3 hq/check.py test [--only NAME]` — upstream Metalio/S31 host tests that run on the Mac without the SDK (exit 0 = pass).
- `python3 hq/check.py health` / `python3 hq/check.py health --json` — git, ESP-IDF SDK present, last firmware package, original flash backup present.
- `sh hq/build.sh` — build the S31 firmware with the upstream CI release flags into `build/boards/packages/` (needs `~/esp/esp-idf-v6.1`, override with `KIIKO_IDF_METALIO47`). Never flashes. It also passes `--vi-profile` (opt-in flag of `tools/build_firmware.py`, CMake `METALIO_VI_PROFILE`, define `KIIKO_VI_PROFILE`, S31 only, default OFF): no embedded `ui-hanzi.bin`/`display-test.png`, no pinyin dictionary (CJK shows as missing glyph, search is literal substring, sort by code point, Chinese IME empty), about 1 MB freed in the OTA slot. Wave 2 (same flag): Vietnamese UI default (`components/kiiko_locale/locales/vi.json` → `python3 tools/gen_ui_locale.py --vi` → `ui_locale_catalog_vi.inc`; the language "English" slot means Vietnamese, labels in `main/setup_state.h`), embedded font swapped to `main/assets/vi/builtin.ttf` (Noto Sans OFL subset, `tools/gen_builtin_font_vi.py`, needs fontTools in a venv), NFD→NFC composer `main/book/vi_nfc.h` (table `tools/gen_vi_nfc.py`) applied in `html_text.c` and `book_txt.c` only under the profile. Wave 3 (same flag): the UI strings missing from `en.json` live only in `vi.json` (`python3 tools/gen_ui_locale.py --vi` merges en keys + vi-only keys; do not run it without `--vi`, it would also regenerate the default catalog), Telex input in `main/ui/vi_telex.c` (pure engine, rules in `vi_telex.h`, used by `ui_keyboard.c`; the key at the bottom right of the keyboard toggles Telex), accent-insensitive search in `components/read_pico_search/` (table `tools/gen_vi_fold.py`), more NFC pairs in `tools/gen_vi_nfc.py`. Tables `vi_telex_table.inc`, `vi_fold_table.inc`, `vi_nfc_table.inc` are generated (tests fail when stale). For an upstream-identical build call `tools/build_firmware.py` directly without the flag.
- `sh hq/sim.sh [app args]` — build + package + open the macOS source simulator (`tools/simulator/`, "Pico Simulator.app") for board metalio47 with the vi profile (`SIM_BOARD=metalio47 SIM_VI=1`): firmware UI/reader C sources compiled on the host, hardware (Wi-Fi, BLE, OTA, USB, front light, haptics, sleep) stubbed in `tools/simulator/src/metalio_stubs.c`. Drop EPUB/TXT into `tools/simulator/Data/card/books/` (fonts: `Data/card/fonts/`; created on first launch, git-ignored; sample Truyện Kiều NFC/NFD texts copied from `tools/simulator/samples/`). App args: `--open /sdcard/books/<file>`, `--snapshot` (writes `Data/mac-preview.png` after 5 s). `SIM_NO_OPEN=1` builds only. Not a test of waveforms or the real panel.
- OPDS library (wave 4, vi profile; page in wave 4b below): `main/opds/` (parser `opds_parse.c`, catalog store `opds_store.c` in NVS namespace `metalio_s31` key `opds_cat_v1`, worker `opds_client.c`, device transport `opds_http_esp.c`), compiled only with `METALIO_VI_PROFILE`. Test `python3 hq/check.py test --only opds` (fixtures `tools/fixtures/opds/`). Calibre example catalog URL for the form: `https://<calibre-host>:8080/opds` (Calibre content server, user/password only over https).
- Online library on the device (vi profile, wave 4b): Tệp (Files) tab > "Chuyển tệp" card > row 4 "Thư viện trực tuyến" (`main/apps/app_opds.c`; the upstream cloud import is still in the menu). Needs a Wi-Fi network saved once in Wi-Fi transfer and a TF card (books go to `books/`). Tap a catalog to browse, "Sửa" on a row edits/deletes it, "Thêm thư viện" adds one (user/password only for https://; a 401 opens a login form that saves them). "Tìm" searches the current catalog (Telex on), a book row opens its detail, "Tải về" downloads (cancel with "Hủy" or the back key), then "Đọc ngay" opens it; the book is already on the shelf. Page helpers in `main/opds/opds_ui.c` (test `python3 hq/check.py test --only opds_ui`).
- Online library in the simulator: `sh hq/sim.sh` links the system libcurl (`tools/simulator/src/opds_http_host.c`, real network, TLS verified, Wi-Fi treated as connected). Headless driving: from `tools/simulator`, `printf 'page 2\ntap 300 1010\ntap 300 504\nrefresh\nquit\n' | ./build/pico-engine` opens Files > online library > Kho Sách and writes `Data/frame.png` after each command (`tap x y` in 684x1216 portrait coordinates). A shelf in a new engine process may show its cached index: send `rescan` after `page 1`. In the simulator a download runs to the end inside one tick (no mid-download cancel).
- Tools + games (vi profile, wave 5a): home page row "Tiện ích & Trò chơi" opens `main/apps/app_fun.c` (hub, shared keyboard editor, navigation; views in `app_fun_tools.c`: Pomodoro, Thói quen, Việc cần làm; `app_fun_games.c`: Sudoku, Dò mìn, Cờ caro; wave 5b-1 `app_fun_games2.c`: Nonogram, Bắn tàu, Cờ 3x3, 2048, Xúc xắc; a view may take swipes through `fun_view_t.swipe`, which also turns off the back swipe below the header). Pure logic in `main/fun/` (`pomodoro.c`, `habit.c`, `todo.c`, `sudoku_gen.c`, `minesweeper.c`, `caro_ai.c`, `fun_blob.c`; 5b-1 `nonogram.c`, `seabattle.c`, `tictactoe.c`, `g2048.c`, `dice.c`), test `python3 hq/check.py test --only fun` (runs `tools/fun_host_test.py` and `tools/fun2_host_test.py`). Saves on the TF card `/.readpico/fun/<name>.bin` (`fun_store.c`, temp + `.bak`; without a card the tools work in memory). Local time: one offset in `main/app/local_time.h` (`KIIKO_LOCAL_UTC_OFFSET`: UTC+9 under the vi profile, upstream UTC+8 otherwise; RTC and system clock stay UTC), used by the status-bar clock, home clock/calendar, date editor, reading-stats day and the fun tools. Wave 5b-2: Caro 2 players + "Đi lại", Minesweeper hold-to-flag, Pomodoro presets/big digits/sessions today/end vibration, habit month view (tap a habit name). Simulator saves seed: `python3 tools/simulator/seed_fun.py` writes habit + to-do saves into `tools/simulator/Data/card/.readpico/fun/` for headless screenshots. Simulator: `printf 'page 0\ntap 342 1050\ntap 134 778\nrefresh\nquit\n' | ./build/pico-engine` opens the hub then Nonogram (hub tiles: tools row y 312, game rows y 568, 778, 988; x 134/342/550; games in order Sudoku, Dò mìn, Cờ caro, Nonogram, Bắn tàu, Cờ 3x3, 2048, Xúc xắc).
- Notes + quotes (vi profile, wave 7a): `main/notes/notes_store.c` (lists `notes`/`quotes`, 200 items each, note text 2047 B, quote 1023 B; TF `/.readpico/notes/<name>.bin` + `.bak`, FNV trailer, an unreadable file is set aside as `.bad` before the next save), `notes_text.c` (sentence split, pixel wrap). Upstream has no text selection, so the reader toolbar tool "Trích" (`main/apps/book_reader_quote.inc`, panel `READER_PANEL_QUOTE`) lists the page sentences: tap one, tap another for the stretch, "Lưu trích dẫn". Hub tile "Ghi chú" (`main/apps/app_fun_notes.c`; typed notes limited to ~450 chars, `NOTE_EDIT_CAP`), quote "Mở sách" uses `app_book_request_open_at`. Test `python3 hq/check.py test --only notes`. Simulator seed: `python3 tools/simulator/seed_notes.py --data <dir>`. Wave 7b: lock style 4 "Ghi chú ghim" (`main/notes/lock_note.c`, hooked in `boards/metalio47/src/main/sleep.c` `draw_wallpaper()` and simulator `engine.c`; `LOCK_STYLE_MAX` in `main/settings.c`), one pinned item over both lists (`note_pin_*`, copy `pinned.bin` next to notes.bin read by the lock screen).
- Reading habits (vi profile, wave 8): hub tile "Chuỗi đọc" (`main/apps/app_fun_streak.c`; opened directly from the reader sheet Thống kê › 30 ngày through `app_fun_open_streak()`, Back returns to the book). Own per-day log `main/fun/streak.c` (pure) + `streak_data.c` (TF `/.readpico/stats/days.bin` + `.bak`, 2190 days of seconds, threshold index in the header), fed by a `KIIKO_VI_PROFILE` hook in `book_ticket_record()` (`book_ticket_data.inc`) and merged by max with upstream's 32-day NVS ring; saves at most every 10 min. Day number and midnight come from the same `KIIKO_LOCAL_UTC_OFFSET` as the rest. The daily goal is upstream's home goal (`app_settings_home_goal_minutes`, default 20 under vi). Test `python3 hq/check.py test --only streak`. Simulator seed: `python3 tools/simulator/seed_streak.py --data <dir>`; hub tile at (590, 300) after `page 0` + `tap 342 1050`.
- Small UI prefs (vi profile, wave 9 + 9b): Settings › Mạng & giờ › "Giao diện & bàn phím" (`main/apps/app_vi_prefs.c`, one NVS byte `vi_prefs` via `main/app/vi_prefs.c`): lunar date on the status bar (`main/app/lunar_vi.c`, test `tools/lunar_host_test.py`), battery % on/off, Telex auto-capitalise (`vi_autocap_wanted`, normal fields only), paper-edge page frame (9b: `ui_reader_body` in `main/ui/ui_reader_layout.h` adds the 18 px inset to the side margins and shrinks the height, `draw_page_frame()` in `app_book.c`, re-typeset on reader `on_enter` when the toggle changed; off = identical layout). Headless simulator shots: `printf 'open /sdcard/books/<file>\nrefresh\nquit\n' | PICO_SIM_DATA=<temp dir with card/books/> tools/simulator/build/pico-engine` (writes `<dir>/frame.png`; settings = `page 3`, prefs row `tap 342 812`, cards at y 262/378/494/610).
- Own OTA channel (vi profile, wave 10a): "Cập nhật hệ thống" talks only to our private channel (the KiikoRead feed would install an image without the vi profile). Pure core `main/ota_vi/ota_vi_core.c` (manifest, ECDSA P-256 signature as 128 hex chars r||s, `ota.txt` parse, decision), `ota_vi_store.c` (NVS `ota_vi_v1`, TF import, PSA verify), `ota_vi_build.c` (build number from `KIIKO_VI_BUILD`, set by `hq/build.sh`); network in the vi branch of `boards/metalio47/src/main/ota_online.c`. Scripts `sh hq/ota_keygen.sh`, `sh hq/ota_publish.sh --notes T [--yes]`; Worker in `infra/ota-worker/` (README = deploy steps, owner-gated). Test `python3 hq/check.py test --only ota_vi` plus `cd infra/ota-worker && npm test`. The public key in `main/ota_vi/ota_pubkey.h` is an all-zero placeholder until keygen runs: the firmware then refuses every update. Simulator: `PICO_SIM_OTA=1 PICO_SIM_OTA_STATE=available|latest|failed|downloading`.
- Lock styles 5 "Bảng tên" and 6 "Thẻ ID" (vi profile, wave 11): pure core `main/notes/lock_plate.c` (fields, versioned blob, text fit, layout, vCard 3.0, QR call into the qrcodegen of the espressif/qrcode component, ECC M), NVS `lock_plate_v1` in `lock_plate_store.c`, drawing in `lock_plate_draw.c` (sets the logical rotation for landscape and restores it; UI font cap 72→200 px under the vi profile in `main/font/ui_font.c`), settings page SETTINGS_LOCK_PLATE in `apps/app_device_settings.c` (Telex editor reused). Personal data lives only in NVS. Test `tools/lock_plate_host_test.py` (needs a build tree under `build/` for qrcodegen.c); simulator `tools/simulator/seed_lock_plate.py --data DIR --style 5|6 …` then `power`.
- Home style "Đơn giản" (vi profile, wave 12): extra choice (`APP_HOME_SIMPLE` = 9, `KIIKO_VI_PROFILE` only) in the home style picker of `main/apps/app_dashboard.c` (long press the home page); default only when NVS `home_widget` is missing (`hs_initial_component`, `settings.c`). Whole-page layout in `render_root_simple()`, pure helpers `main/apps/home_simple.[ch]`, data cached on enter (`simple_refresh_cache`: wave 8 streak + wave 7b `pinned.bin`), tiles open `app_fun_open_notes()` / `app_fun_open_streak(0)`. Test `python3 hq/check.py test --only home_simple`. Headless simulator shots need `sleep` between commands (home scans 300 ms after enter) and a held `down`/`move`/`up` for the long press; seed `seed_streak.py`, pinned item = `pinned.bin` written with `seed_notes.pack(0, [item])`.
- Upstream full CI list: `.github/workflows/build.yml`.

## Safety

**May do on your own**
- Edit `main/`, `components/`, `hq/`, `docs/` within the assigned job; build with `sh hq/build.sh`; run test/health.

**Must not do**
- Do not commit, do not push (the orchestrator session commits after checking).
- Do not flash the device, open a serial monitor on it, or run `esptool` write/erase commands. A serial monitor while the app runs makes the S31 reboot-loop.
- Do not touch eFuses, Secure Boot, flash encryption, the calibration/`model`/`nvs` partitions, or change `partitions.csv` / waveforms / VCOM without the owner's approval.
- Do not read or share `~/Project/metalio-backup/` content: the NVS partition holds Wi-Fi passwords. Only check that the file exists.
- Do not publish builds (GitHub Release, Pages OTA, web flasher) or use the upstream OTA endpoints for our builds.
- Do not remove upstream license headers or notices.

**Requires the owner's approval**
- Flashing any build to the device (the owner flashes, or approves each flash explicitly).
- Creating the GitHub repo / pushing.
- Changing partition layout, bootloader options (`--s31-early-power-key` etc.), or anything that writes outside `ota_0`/`ota_1`.

## Departments

| Work | Assign to | Notes |
|---|---|---|
| Firmware C code, build scripts | `tools-dev` | ESP-IDF, `main/`, `boards/metalio47/` |
| Feature specs | `ba` | `docs/specs/` |
| Screen mockups | `ux-designer` | `docs/mockups/` (540×960 e-ink, grayscale) |
| Run tests | `qa-tester` | `python3 hq/check.py test` |
| Review diffs | `reviewer` | read-only |
| Research (TSM Reader features, licenses) | `researcher` | holdings `docs/rnd/` |

## Upstream updates

- Remote `upstream` = `https://github.com/wegooo-cell/read-pico-reader`. Merge: `git fetch upstream main && git merge upstream/main`. Read `docs/CHANGELOG.md` first.
- `AGENTS.md` conflicts: keep this file; upstream's agent notes live in `docs/UPSTREAM-AGENTS.md` — refresh it with `git show upstream/main:AGENTS.md > docs/UPSTREAM-AGENTS.md`.
- After a merge: `python3 hq/check.py test`, `sh hq/build.sh`, then the owner flashes with "Cập nhật ứng dụng" (keeps data).
- Rollback: original stock firmware v2.0.81 full image in `~/Project/metalio-backup/2026-12-06/` (restore steps in its README, `esptool >= 5.7`).
