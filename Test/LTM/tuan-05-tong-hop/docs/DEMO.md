# Demo bản tổng hợp

Chạy server và hai client. Sau mỗi lần khởi động lại server cần đăng ký lại vì dữ liệu trong RAM.

Client A: /register alice password123 rồi /login alice password123.
Client B: /register bobby password123 rồi /login bobby password123.
A: /add bobby. B: /requests rồi /accept alice. Hai bên /friends để thấy ONLINE.
A: /msg bobby Xin chào. B: /msg alice Chào bạn.

A: /endchat bobby. B nhận CHAT_ENDED. B /logout, A thấy OFFLINE;
A gửi tin cho B sẽ nhận 409, không có tin chờ. B login lại bằng tài khoản RAM cũ
nếu server chưa tắt. /unfriend bobby sẽ chặn chat riêng giữa hai bên.

Muốn demo từ chối: gửi lời mời lại rồi người nhận /reject tên_người_gửi.
Thử /passwd password123 newpassword, /status, sai mật khẩu và tên trùng.
Ctrl+C hoặc /quit đóng client, client còn lại vẫn hoạt động. Xem server.log không có bí mật.
make test kiểm tra tự động; không dùng tài khoản hay mật khẩu thật trong demo.
