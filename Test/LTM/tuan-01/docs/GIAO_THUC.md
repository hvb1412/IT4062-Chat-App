# Tuần 1: chưa có giao thức ứng dụng

Server nhận bao nhiêu byte thì echo lại đúng bấy nhiêu byte. Không có CRLF bắt buộc,
PING/QUIT, tài khoản hoặc nickname. Nhập văn bản bình thường; Ctrl+D dừng chiều gửi.
Socket gửi còn blocking: chỉ demo nội dung ngắn; client không đọc có thể làm server chờ.
Đây là giới hạn cố ý để tuần 2 giải quyết bằng non-blocking và hàng đợi gửi.
