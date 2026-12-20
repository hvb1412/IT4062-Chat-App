# Lộ trình theo kiến thức trên lớp

Hiện tại đã học tới select() trong Chương 3. Chưa có lịch chính thức cho các chương sau;
đây là lịch dự kiến đã được người dùng chọn. Có thể dời mốc nếu tiến độ lớp thay đổi.
Mỗi tuần 5 commit code/người; không dùng commit docs thay chỉ tiêu.
Không bắt buộc TLS, SQLite hoặc PBKDF2 khi chưa được học.

| Tuần | Mục tiêu code | Kiến thức |
|---|---|---|
| 1 | TCP echo bằng select | Chương 2–3: socket, select và stdin/socket |
| 2 | Xử lý luồng TCP và non-blocking | Củng cố Chương 3: buffer, non-blocking, đọc/ghi thiếu byte |
| 3 | Giao thức chat và nickname tạm | Chương 4, dự kiến: lệnh, phản hồi, sự kiện và phiên JOIN |
| 4 | Tài khoản, kết bạn và chat riêng trong RAM | Áp dụng Chương 4 cùng kiến thức C: struct, mảng và trạng thái phiên |
| 5 | Tổng hợp và kiểm tra độ ổn định | Ôn Chương 3–4; Chương 5 là phần tùy chọn khi đã học |

- [Tuần 1: 10 file phiên bản C chạy riêng](../commit-theo-file/tuan-01/README.md)
- [Tuần 2: 10 commit code](../tuan-02/docs/COMMIT_CODE.md)
- [Tuần 3: 10 commit code](../tuan-03/docs/COMMIT_CODE.md)
- [Tuần 4: 10 commit code](../tuan-04/docs/COMMIT_CODE.md)
- [Tuần 5: 10 commit code](../tuan-05-tong-hop/docs/COMMIT_CODE.md)

[Chi tiết lộ trình học](LO_TRINH_HOC.md).

Theo yêu cầu mới, đã có [50 file C độc lập cho từng commit](../commit-theo-file/README.md) cho cả 5 tuần. Dùng bộ này nếu muốn chép từng phiên bản thành server.c/client.c trước khi commit.
