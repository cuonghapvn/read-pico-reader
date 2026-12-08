# TSM Reader: danh sách chức năng và đối chiếu (1.0.18, bổ sung 1.3.4)

Nguồn: https://anhnm.github.io/tsm-reader/, `firmware/manifest.json` (1.0.18, 06/12/2026), `notices.html`. Đọc ngày 07/12/2026.
TSM đóng mã, giấy phép Personal-Study: chỉ học tính năng, tự viết lại.

Cột "Mình": ✓ đã có trong lab-eink-reader (bản `vi`) · ~ có một phần · ✗ chưa có.

## 1. Đọc sách

| Chức năng TSM | Mình |
|---|---|
| Trang viền như mép sách giấy, góc gấp bên phải; tên chương + % ở đáy | ✓ (đợt 9b, công tắc, mặc định tắt) |
| Cỡ chữ 20–120 px, giãn dòng 100–300% | ✓ |
| Font riêng chép vào thẻ TF | ✓ |
| Sách vài nghìn chương vẫn mở được | ✓ (upstream) |
| Lật trang không chớp đen; mở menu không xô dòng | ✓ (upstream) |
| Bôi đen để lưu trích dẫn (kèm tên sách, tác giả) | ~ (7a: chọn theo câu ở nút Trích, chưa bôi theo chữ; upstream không có chọn chữ) |
| Thanh công cụ gọn: Mục lục, Dấu trang, Cài đặt đọc, Đọc, Thêm | ~ (có Mục lục, Dấu trang, Thống kê, Cài đặt đọc, Cài đặt chữ; chưa có Đọc to) |
| Menu Thêm: Thống kê đọc, Đồng bộ tiến độ | ✓ (đợt 6b) |
| Đỡ tốn pin khi đọc | ✓ (upstream) |
| Lề, giãn đoạn, thụt đầu dòng, căn lề, chế độ làm mới, vùng chạm lật trang | ✓ (upstream, TSM không ghi riêng) |

## 2. Định dạng

| Chức năng TSM | Mình |
|---|---|
| EPUB, TXT | ✓ |
| Truyện tranh .xtc (1-bit), .xtch (4 mức xám) | ✗ (gác) |
| Thẻ nhớ exFAT (64 GB trở lên) | ✗ (upstream chỉ FAT16/32) |
| PDF/MOBI/AZW3 không hỗ trợ | — |

## 3. Đọc thành tiếng (TTS)

| Chức năng TSM | Mình |
|---|---|
| Nút Đọc → tam giác phát, tự lật trang | ✗ (gác) |
| Tốc độ 0,8–1,6×, gạch chân câu đang đọc, thanh bên thu gọn | ✗ |
| 3 giọng: tiếng Việt, Việt kèm từ Anh, tiếng Anh; từ điển phát âm CMU | ✗ |
| Chọn giọng, tốc độ, âm lượng, thử loa; tải giọng qua Wi‑Fi hoặc `tsm-voices.zip` 4,3 MB | ✗ |

## 4. Thư viện, kệ sách

| Chức năng TSM | Mình |
|---|---|
| Tìm sách, bộ sưu tập, thư mục, sách mới có bìa | ✓ (upstream) + tìm không dấu (mình) |
| Nút làm mới kệ / Quét lại | ✓ (upstream) |
| Nhập sách báo rõ sách đã có | ✓ (upstream) |
| Màn Chuỗi ngày đọc: tuần này, kỷ lục, lịch tháng, ngưỡng phút | ✓ (mình, wave 8) |
| Thống kê: phút/ngày, mục tiêu, lịch đọc 24 tuần | ✓ (mình, wave 8; upstream chỉ giữ 32 ngày nên có nhật ký riêng) |

## 5. Truyền sách, Wi‑Fi, USB

| Chức năng TSM | Mình |
|---|---|
| Trang web nhỏ để chép, đổi tên, xoá sách | ✓ (upstream) |
| Qua Wi‑Fi, điểm phát của máy, USB như ổ đĩa | ✓ (upstream) |
| Tự thử lại khi Wi‑Fi vừa bật (OPDS, cập nhật tới 8 lần) | ~ |

## 6. OPDS

| Chức năng TSM | Mình |
|---|---|
| Kho Sách tiếng Việt mặc định, thêm Calibre/máy chủ khác | ✓ (4 thư viện cài sẵn + tự thêm, đăng nhập Basic) |
| Chữ OPDS to | ✓ danh sách thư viện + danh mục (đợt 13); trang chi tiết sách chưa |

## 7. Đồng bộ KOReader (KOSync)

| Chức năng TSM | Mình |
|---|---|
| KOSync cho EPUB: Cài đặt → Kết nối; trong sách Thêm → Đồng bộ; tự đồng bộ khi mở/đóng | ✓ (đợt 6a–6c) |
| Đồng bộ thông minh (kéo/đẩy/báo xung đột), khớp sách theo nội dung hoặc tên tệp | ✓ (6b: kéo/đẩy, hỏi khi máy khác đọc xa hơn; khớp theo partial-MD5 hoặc tên tệp) |

## 8. Font, hiển thị

| Chức năng TSM | Mình |
|---|---|
| Font giao diện Be Vietnam Pro; font ghi chú Bokerlam | ~ giao diện Be Vietnam Pro ✓ (đợt 18); Bokerlam ✗ (giấy phép chưa rõ), Ghi chú dùng Noto Sans |
| Chữ to ở Việc cần làm, Ghi chú, nhập sách, Cài đặt, Thẻ ID | ~ (đợt 13 + 17: Ghi chú, Việc cần làm, Cài đặt chính và các trang Cài đặt con (chữ to trong cùng bố cục), Thẻ ID, OPDS danh sách/chi tiết/biểu mẫu; chưa có: danh sách chọn sách để nhập, trang Bluetooth) |
| Chế độ tối không lưu bóng khi đổi tab | ~ (upstream có kệ tối) |
| Lịch âm trên thanh trạng thái (bật/tắt) | ✓ (wave 9) |
| Ẩn/hiện % pin | ✓ (wave 9) |
| Vuốt mép trên: Wi‑Fi, Bluetooth, đèn, rung, khoá chạm, chế độ tối, làm mới; 2 thanh sáng/ấm có thước % | ✓ (upstream quick menu, cần đối chiếu từng nút) |

## 9. Bàn phím

| Chức năng TSM | Mình |
|---|---|
| Telex, tự viết hoa đầu câu | ✓ (wave 9; tắt/bật ở Cài đặt › Giao diện & bàn phím) |
| Phím to viền đậm, Shift chỉ làm mới hàng phím | ~ (upstream) |
| Có số, dấu chấm, Xoá sạch | ~ |
| Phím cam góc dưới trái: giữ về Home mọi nơi, bấm ngắn tuỳ màn | ✓ giữ về Home (wave 14, vi profile; giữ ở Home mở menu chọn hành động của upstream); bấm ngắn = hành động upstream (mặc định làm mới) |

## 10. Trang chủ

| Chức năng TSM | Mình |
|---|---|
| 4 kiểu: Cổ điển, Giá sách (kệ gỗ, cây, mèo đen), Bàn đọc, Đơn giản (bìa to, số liệu, phím tắt/trích dẫn; mặc định khi cài mới) | ~ Đợt 16 thêm Giá sách + Bàn đọc (`home_shelf`/`home_desk`, `home_scenes.inc`). Đơn giản: có (đợt 12, `main/apps/home_simple.[ch]` + `app_dashboard.c`: bìa to, phút hôm nay/mục tiêu, chuỗi đọc, 4 phím tắt, trích dẫn ghim; mặc định khi cài mới, bộ chọn kiểu trang chủ có thêm lựa chọn). Cổ điển/Giá sách/Bàn đọc: không, giữ các kiểu đồng hồ/thư mục của upstream. Đợt 22 thêm "Tự chọn" (xem dòng Trang chủ Tự chọn) |

## 11. Màn hình khoá

| Chức năng TSM | Mình |
|---|---|
| Thẻ ID (xoay ngang, mặt sau QR danh thiếp) | ✓ (11: kiểu khóa "Thẻ ID", mặt sau QR vCard, dọc/ngang) |
| Bảng tên / biển Đang họp, Đi vắng, Không làm phiền; ngang/dọc; 4 khung | ✓ (11) |
| Ghi chú ghim (4 khung) | ✓ (7b một khung; 24: vé xé, kẹp giấy, sổ lò xo, giấy nhớ, chạm ghi chú để đổi khung) |
| Cuống vé đọc | ✓ (upstream) |
| Ghép bìa kệ sách 3 bố cục | ✓ (upstream) |
| Bìa sách toàn màn / PNG trong suốt | ✓ (upstream) |
| Hình nền riêng từ thẻ TF, PIN 4 số | ✓ (upstream) |

## 12. Ứng dụng, tiện ích

| Chức năng TSM | Mình |
|---|---|
| Đồng hồ để bàn số to + ngày + thời tiết; 7 mặt đồng hồ | ✓ (wave 19: trang Giờ có nhiệt độ + biểu tượng khi dữ liệu < 3 giờ; chưa có chữ số to) |
| Thời tiết theo giờ và 7 ngày, độ ẩm, gió, UV (Open-Meteo) | ✓ wave 19: tab Hôm nay (24 giờ) + 7 ngày, chọn thành phố hoặc tìm tên, cache TF |
| Pomodoro 25/5, 50/10, tự đặt; đếm phiên trong ngày; hẹn giờ đếm ngược có chuông; nút +/− | ✓ (5b-2: 25/5, 50/10, tự đặt, số phút to, đếm phiên hôm nay; "chuông" = rung ngắn vì S31 không có loa) |
| Thói quen: tích ngày, chuỗi, xem tháng | ✓ (5b-2: xem tháng trong 64 ngày lưu, sửa 7 ngày gần nhất) |
| Thẻ ID: ảnh đại diện, mã vạch | ✓ (24: ảnh từ TF xử lý một lần rồi lưu bitmap 192x192 4 mức xám, Code 128 B của mã số ≤ 20 ký tự) |
| Ghi chú: Telex, trích dẫn từ sách, ghim lên màn khoá | ✓ (7a–7b) |
| Việc cần làm: chạm một lần để xong | ✓ |
| Kho ứng dụng và trò chơi: Tải thêm / Gỡ (giữ dữ liệu) | ✗ |
| Màn Giới thiệu | ~ |

## 13. Trò chơi (lưu ván dở vào thẻ nhớ)

| Chức năng TSM | Mình |
|---|---|
| Caro 15×15, đấu máy hoặc 2 người, hoàn tác | ✓ (5b-2: 2 người, đi lại tới 16 nước) |
| Nonogram 5×5, 8×8, 10×10, giải bằng suy luận | ✓ (5b-1: đề sinh ngẫu nhiên, chỉ giữ đề giải được bằng suy luận hàng/cột, duy nhất một lời giải) |
| Bắn tàu, xếp hạm đội tự do/ngẫu nhiên | ✓ (5b-1: 5/4/3/3/2, tàu không chạm nhau, máy săn theo ô chẵn lẻ rồi bám mục tiêu) |
| Sudoku: ghi chú nháp, kiểm ô sai | ✓ |
| Dò mìn: chạm mở, giữ cắm cờ | ✓ (giữ ô cắm cờ, vẫn có nút chế độ cờ) |
| 2048: vuốt 4 hướng, điểm cao | ✓ (5b-1: vuốt hoặc nút hướng, kỷ lục lưu thẻ, hoàn tác một nước) |
| Tic Tac Toe với máy | ✓ (5b-1: "Cờ 3x3", Dễ/Khó, Khó không bao giờ thua, đổi người đi trước) |
| Xúc xắc 1–6 viên | ✓ (5b-1) |
| Nuôi thỏ ảo | ✗ (gác) |

## 14. Hệ thống, cập nhật

| Chức năng TSM | Mình |
|---|---|
| Cài đặt dạng tab (nhanh, bàn phím, trang đọc) | ~ (upstream) |
| Sao lưu cài đặt ra thẻ | ✓ (upstream) |
| Ghi log khởi động lại bất thường `.metalio_s31/recovery.log` | ~ (upstream có ghi crash RTC) |
| Cập nhật qua Wi‑Fi từ trang bản Việt; thử lại 8 lần; tự dọn RAM | ✓ (10a–10b: kênh riêng ota-eink.cuongn.com, ký số, thử lại 8 lần; chưa kiểm trên máy) |
| Cập nhật qua thẻ TF `Metalio-S31-update.bin` | ✓ (upstream) |
| Nạp qua web (esptool-js): Cập nhật ứng dụng / Cài mới toàn phần | ✓ (đợt 15: https://eink.cuongn.com; chưa nạp thử với máy) |
| Khôi phục cổng USB trong Cài đặt | ✓ (upstream) |
| Sửa % pin kẹt rồi nhảy | ? (cần kiểm) |

## 15. Bổ sung theo TSM 1.3.4 (manifest 08/12/2026, đọc 09/12/2026)

Mục mới so với 1.0.18 mà mình chưa có hoặc mới có một phần. "Đợt" = đợt dự kiến trong `docs/ROADMAP.md`.

| Chức năng TSM 1.3.4 | Mình | Đợt |
|---|---|---|
| Tra từ khi đọc: chọn chữ → Tra từ, từ điển Việt‑Việt / Anh‑Việt tải về thẻ | ~ (20: chọn từ theo chip của trang, không bôi theo chữ; từ điển Wiktionary tự dựng bằng `tools/dict_build.py`, chép vào thẻ TF; trang Tra từ gõ Telex ở Ghi chú) | 20 |
| Bôi đen theo chữ (không chỉ theo câu) để trích dẫn / tra từ | ~ (theo câu) | 20 |
| Xoay màn hình khi đọc: dọc, ngang trái, ngang phải; nhớ theo từng sách | ✓ (đợt 21, vi profile; chạm giữa trang trả về dọc để mở thanh công cụ; chưa thử trên máy) | 21 |
| 5 kiểu khung trang trong Hiển thị đọc | ✓ (đợt 21: Tắt, Mép giấy, Viền mảnh, Viền đôi, Góc; chọn ở Giao diện & bàn phím) | 21 |
| Trang chủ Tự chọn: 8 bố cục, hơn 40 khối (sách, đồng hồ lật số, lịch, trích dẫn, lời nhắn, bầu trời đêm...), 3 kiểu khung khối, giữ ô để đổi khối | ~ Đợt 22: 8 bố cục, 27 khối vững (mỗi khối có bản nhỏ và lớn), 3 kiểu khung, giữ ô để chọn khối, giữ chỗ trống hoặc nút "Bố cục & khung" để đổi bố cục; blob NVS `home_custom_v1`; chưa có 40 khối như TSM. Chưa thử trên máy | 22 |
| Trang chủ Giá sách (kệ gỗ, gáy sách cao thấp, chậu cây, mèo đen) và Bàn đọc | ✓ (đợt 16, vi profile; chưa thử trên máy) | 16 |
| Thư viện dạng ô: Đang đọc, số sách, thời gian đọc tuần, bộ sưu tập, thư mục | ✓ (đợt 23, vi profile; "Bộ sưu tập" = sách yêu thích vì upstream chưa có bộ sưu tập; chưa thử trên máy) | 23 |
| Font Be Vietnam Pro (giao diện) + Bokerlam (tên sách, tiêu đề lớn, Ghi chú, Việc cần làm) | ✗ | 18 |
| Chữ to ở nhập sách, Cài đặt con, OPDS chi tiết | ~ (17: Cài đặt con + OPDS chi tiết xong; còn nhập sách, Bluetooth) | – |
| Đồng hồ có thời tiết; app Thời tiết theo giờ + 7 ngày, độ ẩm, gió, UV (Open-Meteo) | ✓ (wave 19) | 19 |
| Ghi chú ghim 4 khung trang trí (vé xé, kẹp giấy, sổ lò xo, giấy nhớ), chạm để đổi khung | ✓ | 24 |
| Thẻ ID: ảnh đại diện, mã vạch | ✓ | 24 |
| Tắt máy tự động sau 10/30/60/120 phút | ✓ (wave 25: upstream chỉ có khóa 1/5/10 phút + tắt sau 10 phút ngủ; mình thêm mức tắt hẳn, tính từ lần chạm cuối) | 25 |
| Trang Thông tin pin | ✓ (wave 25: %, mV, sạc, ước tính, lần sạc đầy, nhiệt độ PMU; chip không báo chu kỳ/độ chai) | 25 |
| Gán phím: đổi chức năng phím cứng, phím cảm ứng, nút AI khi đọc và ngoài sách | ~ (upstream đã có gán phím/giữ/vùng chạm khi đọc + menu phím cam; wave 25b thêm trang "Gán phím": phím trang + phím cam bấm ngắn ngoài sách, 9 hành động, giữ phím cam = Trang chủ cố định) | 25b |
| Cài đặt nhanh dạng ô chữ to: Ngủ ngay, xoay màn, chụp màn hình, đèn +/− | ~ (upstream có ô Wi-Fi/Bluetooth/làm mới/đèn + 2 thanh trượt; wave 25b thêm ô "Ngủ ngay" và "Xoay" (chỉ khi mở sách); đèn +/− đã có dạng thanh trượt; chưa có chụp màn hình, chưa có nhãn chữ trên ô) | 25b |
| Ghi nhật ký khởi động lại bất thường `.metalio_s31/recovery.log` | ✓ (wave 25: xoay 64 KB, trình xem ở Cập nhật & khôi phục) | 25 |
| Màn Cập nhật: nút Dọn bộ nhớ và thử lại; tự khởi động lại rồi kiểm tra | ✓ (wave 25; kiểm lại chạy ở lần mở trang Cập nhật kế tiếp) | 25 |
| Trang web Chuyển tệp kiểu điện thoại, 5 tab (Máy, Sách, Giao diện, Màn chờ, Cài đặt), lưu ngay | ✓ (wave 26: tiếng Việt, ưu tiên điện thoại, cắt ảnh màn chờ trong trình duyệt; chưa thử trên máy) | 26 |
| Kho ứng dụng và trò chơi: Tải thêm / Gỡ (giữ dữ liệu) | ✗ | gác |
| Đọc thành tiếng, màn Nghe sách, phím lật trang thành âm lượng | ✗ | gác: cần xác nhận phần cứng loa |
| Ghi âm (ghi, nghe lại, xoá); tai nghe Bluetooth cho sách nói, ghi âm, chuông | ✗ | gác: upstream không có driver âm thanh, chưa rõ chân codec/loa/mic trên máy |
| Truyện tranh XTC/XTCH; thẻ exFAT; nuôi thỏ ảo | ✗ | gác (như cũ) |
