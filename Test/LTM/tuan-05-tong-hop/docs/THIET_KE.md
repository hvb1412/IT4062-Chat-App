# Thiết kế theo kiến thức Chương 3–4

- main.c: TCP và select, mảng 64 kết nối, hàng đợi ghi non-blocking.
- stream.c/net.c: xử lý truyền dòng CRLF, giới hạn buffer, gửi thiếu byte/EAGAIN.
- app.c: struct account, mảng users và ma trận requests/friend_table trong RAM.
- direct.c: chỉ gửi cho bạn online; danh tính lấy từ phiên.
- audit.c: log văn bản bằng stdio và timeout bằng đồng hồ đơn điệu.
- client/main.c: select stdin/socket, /status, connect/close timeout, tín hiệu Ctrl+C.

Chương 3 cung cấp cơ chế I/O; Chương 4 cung cấp cách nghĩ về lệnh, response, event và phiên.
Các điều kiện và cấu trúc dữ liệu cụ thể do nhóm thiết kế; không coi toàn bộ đồ án là code có sẵn trong lecture.
Chương 5/TLS chưa bắt buộc. SQLite/PBKDF2 không được dạy trong note nên không dùng mặc định.

Giới hạn: tối đa 100 tài khoản; RAM mất khi tắt; chưa hash/TLS/GUI/nhóm/offline,
chưa DNS/IPv6 hoặc kiểm tra UTF-8. Mật khẩu giả không được ghi vào log/đĩa nhưng vẫn
hiện trên terminal và truyền rõ trên TCP. Log chưa xoay vòng, chưa kiểm tra tải lớn/LAN.
CHAT_LOG chọn đường dẫn log; CHAT_GUEST_SECONDS=120, CHAT_IDLE_SECONDS=900,
CHAT_WRITE_SECONDS=30 là mặc định. Timeout nhận 1–86400 giây, sai thì dùng mặc định.
