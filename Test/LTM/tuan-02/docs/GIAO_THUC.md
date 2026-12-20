# Tuần 2: quy ước tối thiểu để kiểm tra truyền dòng

Mỗi dòng kết thúc CRLF, tối đa 4096 byte. PING → 100 PONG, QUIT → 100 BYE rồi đóng.
Lệnh khác → 400 UNKNOWN COMMAND. /ping và /quit là phím tắt ở client.
Không có tài khoản, kết bạn, nickname hoặc chat. Các lệnh thử dùng để chứng minh
parser xử lý TCP chia/gộp; chưa triển khai toàn bộ giao thức ứng dụng Chương 4.
