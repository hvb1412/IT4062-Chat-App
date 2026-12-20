# Tuần 4 — mỗi commit một file C

Áp dụng Chương 4: tài khoản RAM và kết bạn.

| File mẫu | Chép thành | Chức năng mới | Message gợi ý |
|---|---|---|---|
| [A01-server.c](nguoi-a/A01-server.c) | `server.c` | Lưu tài khoản trong mảng RAM và xử lý REGISTER | `feat: lưu tài khoản trong mảng RAM và xử lý REGISTER` |
| [A02-server.c](nguoi-a/A02-server.c) | `server.c` | Thêm LOGIN, LOGOUT, PASSWD và một phiên mỗi tài khoản | `feat: thêm LOGIN, LOGOUT, PASSWD và một phiên mỗi tài khoản` |
| [A03-server.c](nguoi-a/A03-server.c) | `server.c` | Thêm mảng lời mời ADD/REQUESTS | `feat: thêm mảng lời mời ADD/REQUESTS` |
| [A04-server.c](nguoi-a/A04-server.c) | `server.c` | Chấp nhận/từ chối, danh sách, hủy bạn và presence | `feat: chấp nhận/từ chối, danh sách, hủy bạn và presence` |
| [A05-server.c](nguoi-a/A05-server.c) | `server.c` | Chuyển MSG/ENDCHAT cho bạn đang online | `feat: chuyển MSG/ENDCHAT cho bạn đang online` |
| [B01-client.c](nguoi-b/B01-client.c) | `client.c` | Đổi CLI nickname sang lệnh tài khoản/kết bạn | `feat: đổi CLI nickname sang lệnh tài khoản/kết bạn` |
| [B02-client.c](nguoi-b/B02-client.c) | `client.c` | Kiểm tra tham số tài khoản trước khi gửi | `feat: kiểm tra tham số tài khoản trước khi gửi` |
| [B03-client.c](nguoi-b/B03-client.c) | `client.c` | Kiểm tra đích lời mời và lệnh bạn bè | `feat: kiểm tra đích lời mời và lệnh bạn bè` |
| [B04-client.c](nguoi-b/B04-client.c) | `client.c` | Kiểm tra MSG có nội dung và không quá 1000 byte | `feat: kiểm tra MSG có nội dung và không quá 1000 byte` |
| [B05-client.c](nguoi-b/B05-client.c) | `client.c` | Tự lấy danh sách bạn sau khi đăng nhập thành công | `feat: tự lấy danh sách bạn sau khi đăng nhập thành công` |

Thứ tự phối hợp gợi ý: **A1 → B1 → A2 → B2 → A3 → B3 → A4 → B4 → A5 → B5**.

Mỗi người chép lần lượt 01–05 vào cùng tên đích, không chép đồng thời cả năm file. Chạy thử và xem git diff trước khi commit/push. Mỗi mốc vẫn có thể cần nhiều buổi để đọc hiểu và kiểm tra.

Build: `gcc -std=c11 -Wall -Wextra -Wpedantic -Werror server.c -o server` hoặc tương tự client.c. Không cần net.h hoặc module khác.

[Hướng dẫn chép và commit](../README.md).
