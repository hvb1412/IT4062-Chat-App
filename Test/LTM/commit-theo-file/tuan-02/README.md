# Tuần 2 — mỗi commit một file C

Củng cố truyền dòng và non-blocking Chương 3.

| File mẫu | Chép thành | Chức năng mới | Message gợi ý |
|---|---|---|---|
| [A01-server.c](nguoi-a/A01-server.c) | `server.c` | Thêm parser CRLF và hàng đợi có giới hạn, chưa ghép vào vòng echo | `feat: thêm parser CRLF và hàng đợi có giới hạn, chưa ghép vào vòng echo` |
| [A02-server.c](nguoi-a/A02-server.c) | `server.c` | Thêm hàm non-blocking và giữ phần send chưa gửi hết để dùng ở bước kế tiếp | `feat: thêm hàm non-blocking và giữ phần send chưa gửi hết để dùng ở bước kế tiếp` |
| [A03-server.c](nguoi-a/A03-server.c) | `server.c` | Ghép parser, socket non-blocking và select đọc/ghi; PING trả PONG | `feat: ghép parser, socket non-blocking và select đọc/ghi; PING trả PONG` |
| [A04-server.c](nguoi-a/A04-server.c) | `server.c` | Thêm ECHO để kiểm chứng nhiều frame văn bản | `feat: thêm ECHO để kiểm chứng nhiều frame văn bản` |
| [A05-server.c](nguoi-a/A05-server.c) | `server.c` | Thêm QUIT, gửi hết hàng đợi trước khi đóng | `feat: thêm QUIT, gửi hết hàng đợi trước khi đóng` |
| [B01-client.c](nguoi-b/B01-client.c) | `client.c` | Thêm parser và hàng đợi CRLF phía client làm nền cho bước sau | `feat: thêm parser và hàng đợi CRLF phía client làm nền cho bước sau` |
| [B02-client.c](nguoi-b/B02-client.c) | `client.c` | Thay truyền byte thô bằng CRLF, đọc/ghi đệm không chặn | `feat: thay truyền byte thô bằng CRLF, đọc/ghi đệm không chặn` |
| [B03-client.c](nguoi-b/B03-client.c) | `client.c` | Đổi lệnh /ping ở terminal thành PING trên mạng | `feat: đổi lệnh /ping ở terminal thành PING trên mạng` |
| [B04-client.c](nguoi-b/B04-client.c) | `client.c` | Đổi /echo TEXT thành frame ECHO TEXT | `feat: đổi /echo TEXT thành frame ECHO TEXT` |
| [B05-client.c](nguoi-b/B05-client.c) | `client.c` | Thêm /quit và kết thúc nhập sau khi đã xếp lệnh QUIT | `feat: thêm /quit và kết thúc nhập sau khi đã xếp lệnh QUIT` |

Thứ tự phối hợp gợi ý: **A1 → A2 → B1 → A3 → B2 → B3 → A4 → B4 → A5 → B5**.

Mỗi người chép lần lượt 01–05 vào cùng tên đích, không chép đồng thời cả năm file. Chạy thử và xem git diff trước khi commit/push. Mỗi mốc vẫn có thể cần nhiều buổi để đọc hiểu và kiểm tra.

Build: `gcc -std=c11 -Wall -Wextra -Wpedantic -Werror server.c -o server` hoặc tương tự client.c. Không cần net.h hoặc module khác.

[Hướng dẫn chép và commit](../README.md).
