# Tuần 4–5: giao thức tài khoản, kết bạn và chat riêng

CRLF, tối đa 4096 byte/frame; cấm NUL/CR/LF và ký tự điều khiển trong nội dung.
Client chuyển lệnh /login thành LOGIN, /msg thành MSG.

| Lệnh | Ý nghĩa |
|---|---|
| REGISTER name password | Tạo tài khoản RAM, tên 3–24 ký tự a-z/0-9/_, mật khẩu giả 8–128 byte không dấu cách |
| LOGIN name password | Một phiên online cho mỗi tài khoản |
| LOGOUT, PASSWD old new | Đăng xuất / đổi mật khẩu RAM |
| ADD name, REQUESTS | Gửi lời mời / xem lời mời nhận được |
| ACCEPT name, REJECT name | Xử lý lời mời đã nhận |
| UNFRIEND name, FRIENDS | Hủy bạn / danh sách và trạng thái |
| MSG name text | Gửi cho bạn đang online, nội dung 1–1000 byte |
| ENDCHAT name | Thông báo dừng cuộc trò chuyện |
| PING, QUIT | Kiểm tra / đóng kết nối |

Response: 100 thành công; 400 cú pháp, 401 chưa login, 403 sai quyền/mật khẩu,
404 không tồn tại, 409 trùng hoặc offline, 503 người nhận quá chậm, 507 đầy tài khoản.
Danh sách có ITEM, kết thúc 100 END. EVENT có thể xen giữa các response:
ONLINE, OFFLINE, FRIEND_REQUEST, FRIEND_ACCEPTED, FRIEND_REJECTED, UNFRIENDED,
CHAT_ENDED; tin đến dạng EVENT DM sender text. Sender lấy từ phiên, không từ nội dung client khai.

100 SENT chỉ xác nhận xếp hàng đợi server, không phải ACK hay bằng chứng đã đọc.
Không lưu tin offline hoặc tin nhóm. Tối đa 64 kết nối, 100 tài khoản, hàng đợi 16384 byte/client.
Tài khoản, lời mời, quan hệ bạn bè và mật khẩu giả chỉ nằm trong RAM; tắt server mất hết.
Không hash/TLS, không dùng dữ liệu thật. Đây là bản demo học giao thức, chưa phải hệ thống dùng thực tế.
Tuần 5 bổ sung log UTC, timeout, giới hạn login sai và /status; chưa yêu cầu Chương 5.
