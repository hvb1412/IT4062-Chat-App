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

## Điều kiện chuyển tuần

1. Giải thích được socket → bind/listen/accept và select; chạy được hai client echo.
2. Giải thích được TCP là luồng byte, buffer và gửi thiếu; chạy test chia/gộp frame.
3. Đã học Chương 4 hoặc được hướng dẫn giao thức: hiểu JOIN/PMSG, response và event.
4. Hiểu struct/mảng, kiểm tra quyền và trạng thái đăng nhập; tự chạy luồng kết bạn/chat.
5. Tích hợp, kiểm thử và bảo vệ. Chương 5 chỉ học thêm khi lớp tới, không tự thêm tính năng ngoài phạm vi.

SQLite/PBKDF2 của bản trước là phần mở rộng ngoài lecture note, đã tách khỏi bản build mặc định.
Muốn lưu tài khoản qua restart hoặc tăng bảo mật phải bổ sung riêng sau khi thống nhất yêu cầu môn.
