# Roadmap — lab-eink-reader

| # | Item | Status |
|---|---|---|
| 0 | Fork KiikoRead, ESP-IDF v6.1, holdings wrappers, original flash backup (2026-12-06, stock v2.0.81) | done |
| 1 | First local S31 build (`sh hq/build.sh`): 0.3.3-rc118, 5.0 MB app, only 9 KB free in the 5 MB OTA slot. Wave 1 `vi` profile (`--vi-profile`, on in `hq/build.sh`): drops the Hanzi UI font, pinyin dictionary and display-test image, app 4,189,184 bytes, 1,053,696 B (about 1.0 MB) free; without the flag the build is unchanged (5,233,696 B) | done |
| 2 | Owner flashes our build ("Cài mới toàn phần" first time), check reader/TF/Wi-Fi; on the `vi` build also check CJK text shows missing-glyph boxes without crashing, shelf search is plain substring, image list has no built-in test picture | todo |
| 3 | Vietnamese UI strings + Telex keyboard (TSM Reader parity, own implementation) | todo |
| 4 | Owner's own features (to be decided) | todo |
