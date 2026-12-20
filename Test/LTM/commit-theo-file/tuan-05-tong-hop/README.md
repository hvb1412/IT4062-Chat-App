# Tuần 5 — mỗi commit một file C

Bộ QA cho cặp A05/B05: [hướng dẫn unit test, coverage và chịu tải](../../tuan-05-tong-hop/docs/KIEM_THU.md).
Để chép test vào repo chỉ có server.c/client.c, dùng [gói kiểm thử](kiem-thu/README.md).

Tổng hợp và kiểm tra; chưa bắt buộc Chương 5.

| File mẫu | Chép thành | Chức năng mới | Message gợi ý |
|---|---|---|---|
| [A01-server.c](nguoi-a/A01-server.c) | `server.c` | Thêm audit log UTC không chứa mật khẩu/nội dung tin | `feat: thêm audit log UTC không chứa mật khẩu/nội dung tin` |
| [A02-server.c](nguoi-a/A02-server.c) | `server.c` | Đóng kết nối idle theo đồng hồ đơn điệu | `feat: đóng kết nối idle theo đồng hồ đơn điệu` |
| [A03-server.c](nguoi-a/A03-server.c) | `server.c` | Giới hạn năm lần login sai trên một kết nối | `feat: giới hạn năm lần login sai trên một kết nối` |
| [A04-server.c](nguoi-a/A04-server.c) | `server.c` | Đóng client khi hàng đợi ghi không tiến triển quá hạn | `feat: đóng client khi hàng đợi ghi không tiến triển quá hạn` |
| [A05-server.c](nguoi-a/A05-server.c) | `server.c` | Áp dụng giới hạn thử sai cả khi đổi mật khẩu | `feat: áp dụng giới hạn thử sai cả khi đổi mật khẩu` |
| [B01-client.c](nguoi-b/B01-client.c) | `client.c` | Kết nối non-blocking có timeout và kiểm tra SO_ERROR | `feat: kết nối non-blocking có timeout và kiểm tra SO_ERROR` |
| [B02-client.c](nguoi-b/B02-client.c) | `client.c` | Ctrl+C gửi QUIT và dừng có kiểm soát | `feat: ctrl+C gửi QUIT và dừng có kiểm soát` |
| [B03-client.c](nguoi-b/B03-client.c) | `client.c` | Theo dõi danh tính client và lệnh /status | `feat: theo dõi danh tính client và lệnh /status` |
| [B04-client.c](nguoi-b/B04-client.c) | `client.c` | Giới hạn chờ server đóng kết nối sau EOF/QUIT | `feat: giới hạn chờ server đóng kết nối sau EOF/QUIT` |
| [B05-client.c](nguoi-b/B05-client.c) | `client.c` | Cho phép cấu hình connect timeout 1..30 giây ở dòng lệnh | `feat: cho phép cấu hình connect timeout 1..30 giây ở dòng lệnh` |

Thứ tự phối hợp gợi ý: **A1 → B1 → A2 → B2 → A3 → B3 → A4 → B4 → A5 → B5**.

Mỗi người chép lần lượt 01–05 vào cùng tên đích, không chép đồng thời cả năm file. Chạy thử và xem git diff trước khi commit/push. Mỗi mốc vẫn có thể cần nhiều buổi để đọc hiểu và kiểm tra.

Build: `gcc -std=c11 -Wall -Wextra -Wpedantic -Werror server.c -o server` hoặc tương tự client.c. Không cần net.h hoặc module khác.

[Hướng dẫn chép và commit](../README.md).

Bản cuối dùng **A05-server.c** và **B05-client.c**. Client nhận thêm tham số timeout tùy chọn 1–30 giây: `./client 127.0.0.1 5000 5`. Tài khoản/bạn bè chỉ ở RAM.
