# Tuần 3: giao thức Chương 4

Kế thừa CRLF và PING/QUIT. /help ở client liệt kê lệnh.

| Lệnh | Phản hồi/sự kiện |
|---|---|
| JOIN nickname | 100 JOINED; 400 tên sai; 409 tên đã dùng |
| WHO | ITEM USER name, kết thúc 100 END |
| PMSG name text | 100 SENT; người nhận thấy EVENT PMSG sender text |

Tên dài 3–24 ký tự a-z/0-9/_. PMSG yêu cầu JOIN trước, nội dung tối đa 1000 byte.
Chưa có mật khẩu, tài khoản hay bạn bè. Nickname gắn với kết nối và được trả lại
khi QUIT/ngắt TCP; không coi JOIN là xác thực bảo mật. Tham khảo cách thiết kế ở
mục 4.3 bài giảng, cú pháp và mã lỗi có điều chỉnh cho đồ án.
