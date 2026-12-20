# Tuần 1 — mỗi commit một file C

Socket/select Chương 3.

| File mẫu | Chép thành | Chức năng mới | Message gợi ý |
|---|---|---|---|
| [A01-server.c](nguoi-a/A01-server.c) | `server.c` | Tạo listener và nhận một kết nối | `feat: tạo listener và nhận một kết nối` |
| [A02-server.c](nguoi-a/A02-server.c) | `server.c` | Echo một khối dữ liệu | `feat: echo một khối dữ liệu` |
| [A03-server.c](nguoi-a/A03-server.c) | `server.c` | Lặp nhiều tin và phục vụ client lần lượt | `feat: lặp nhiều tin và phục vụ client lần lượt` |
| [A04-server.c](nguoi-a/A04-server.c) | `server.c` | Dùng select phục vụ nhiều client | `feat: dùng select phục vụ nhiều client` |
| [A05-server.c](nguoi-a/A05-server.c) | `server.c` | Xử lý tín hiệu và lỗi I/O | `feat: xử lý tín hiệu và lỗi I/O` |
| [B01-client.c](nguoi-b/B01-client.c) | `client.c` | Kết nối TCP từ địa chỉ/cổng nhập | `feat: kết nối TCP từ địa chỉ/cổng nhập` |
| [B02-client.c](nguoi-b/B02-client.c) | `client.c` | Gửi thông điệp cố định | `feat: gửi thông điệp cố định` |
| [B03-client.c](nguoi-b/B03-client.c) | `client.c` | Nhập một dòng và in echo | `feat: nhập một dòng và in echo` |
| [B04-client.c](nguoi-b/B04-client.c) | `client.c` | Dùng select cho bàn phím và mạng | `feat: dùng select cho bàn phím và mạng` |
| [B05-client.c](nguoi-b/B05-client.c) | `client.c` | Phân biệt lỗi/EOF và xử lý EINTR | `feat: phân biệt lỗi/EOF và xử lý EINTR` |

Thứ tự phối hợp gợi ý: **A1 → B1 → A2 → B2 → B3 → A3 → B4 → A4 → A5 → B5**.

Mỗi người chép lần lượt 01–05 vào cùng tên đích, không chép đồng thời cả năm file. Chạy thử và xem git diff trước khi commit/push. Mỗi mốc vẫn có thể cần nhiều buổi để đọc hiểu và kiểm tra.

Build: `gcc -std=c11 -Wall -Wextra -Wpedantic -Werror server.c -o server` hoặc tương tự client.c. Không cần net.h hoặc module khác.

[Hướng dẫn chép và commit](../README.md).
