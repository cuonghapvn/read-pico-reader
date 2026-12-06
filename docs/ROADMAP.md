# Roadmap — lab-eink-reader

| # | Item | Status |
|---|---|---|
| 0 | Fork KiikoRead, ESP-IDF v6.1, holdings wrappers, original flash backup (2026-12-06, stock v2.0.81) | done |
| 1 | First local S31 build (`sh hq/build.sh`): 0.3.3-rc118, 5.0 MB app, only 9 KB free in the 5 MB OTA slot. Wave 1 `vi` profile (`--vi-profile`, on in `hq/build.sh`): drops the Hanzi UI font, pinyin dictionary and display-test image, app 4,189,184 bytes, 1,053,696 B (about 1.0 MB) free; without the flag the build is unchanged (5,233,696 B) | done |
| 2 | Owner flashes our build ("Cài mới toàn phần" first time), check reader/TF/Wi-Fi; on the `vi` build also check CJK text shows missing-glyph boxes without crashing, shelf search is plain substring, image list has no built-in test picture. Wave 2 is in the same `vi` build (app 3,932,096 B, 1,310,784 B free): Vietnamese UI by default (`vi.json`), Noto Sans Latin+Vietnamese UI/reading font (93 KB, replaces the 398 KB Noto SC subset), NFD to NFC composition in EPUB/TXT text. Also check: UI reads Vietnamese, Settings > Language shows "Tiếng Việt"/"Nguyên bản", an NFD Vietnamese EPUB/TXT shows correct tone marks, calendar weekday letters (CN, T2..T7) fit, and the 173 UI strings missing from en.json still show as boxes | todo |
| 3 | Wave 3: translate the 173 UI strings missing from en.json (`tools/gen_ui_locale.py --collect`), hard-coded English on boot/onboarding, Telex keyboard, accent-insensitive search (own implementation) | todo |
| 4 | OPDS catalog browser + preset "Kho Sách tiếng Việt" + Calibre, download books to TF over Wi-Fi (owner chose 2026-12-06, TSM parity, own code) | todo |
| 5 | Widgets (Pomodoro, habit tracker, to-do) + games (Sudoku, Minesweeper, Caro, Nonogram, Sea Battle, Tic Tac Toe), 20–50 KB each, after 4 (owner chose 2026-12-06) | todo |
| — | Not planned now: TTS (vtts), XTC/XTCH comics, weather, virtual pet | parked |
