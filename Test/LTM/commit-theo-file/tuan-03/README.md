# Tuần 3 — mỗi commit một file C

Giao thức Chương 4: JOIN/WHO/PMSG.

| File mẫu | Chép thành | Chức năng mới | Message gợi ý |
|---|---|---|---|
| [A01-server.c](nguoi-a/A01-server.c) | `server.c` | Gắn nickname tạm bằng JOIN, chưa gửi tin | `feat: gắn nickname tạm bằng JOIN, chưa gửi tin` |
| [A02-server.c](nguoi-a/A02-server.c) | `server.c` | Ngăn nickname trùng trên hai kết nối | `feat: ngăn nickname trùng trên hai kết nối` |
| [A03-server.c](nguoi-a/A03-server.c) | `server.c` | Liệt kê nickname bằng WHO và 100 END | `feat: liệt kê nickname bằng WHO và 100 END` |
| [A04-server.c](nguoi-a/A04-server.c) | `server.c` | Thêm PMSG và kiểm tra trạng thái JOIN | `feat: thêm PMSG và kiểm tra trạng thái JOIN` |
| [A05-server.c](nguoi-a/A05-server.c) | `server.c` | Phát EVENT LEFT cho các client khi một nickname ngắt kết nối | `feat: phát EVENT LEFT cho các client khi một nickname ngắt kết nối` |
| [B01-client.c](nguoi-b/B01-client.c) | `client.c` | Dịch slash command sang động từ giao thức | `feat: dịch slash command sang động từ giao thức` |
| [B02-client.c](nguoi-b/B02-client.c) | `client.c` | Thêm trợ giúp lệnh JOIN/WHO/PMSG | `feat: thêm trợ giúp lệnh JOIN/WHO/PMSG` |
| [B03-client.c](nguoi-b/B03-client.c) | `client.c` | Chặn PMSG thiếu người nhận hoặc nội dung quá dài ở client | `feat: chặn PMSG thiếu người nhận hoặc nội dung quá dài ở client` |
| [B04-client.c](nguoi-b/B04-client.c) | `client.c` | Hiển thị rõ các EVENT gửi chủ động từ server | `feat: hiển thị rõ các EVENT gửi chủ động từ server` |
| [B05-client.c](nguoi-b/B05-client.c) | `client.c` | Tự yêu cầu WHO sau khi JOIN thành công | `feat: tự yêu cầu WHO sau khi JOIN thành công` |

Thứ tự phối hợp gợi ý: **A1 → B1 → A2 → A3 → B2 → A4 → B3 → B4 → A5 → B5**.

Mỗi người chép lần lượt 01–05 vào cùng tên đích, không chép đồng thời cả năm file. Chạy thử và xem git diff trước khi commit/push. Mỗi mốc vẫn có thể cần nhiều buổi để đọc hiểu và kiểm tra.

Build: `gcc -std=c11 -Wall -Wextra -Wpedantic -Werror server.c -o server` hoặc tương tự client.c. Không cần net.h hoặc module khác.

[Hướng dẫn chép và commit](../README.md).
