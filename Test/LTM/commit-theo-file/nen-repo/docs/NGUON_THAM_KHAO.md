# Nguồn tham khảo

Repo giảng dạy do người dùng cung cấp: [mxngocqb/IT4062](https://github.com/mxngocqb/IT4062),
commit tham khảo `a84c2a9f84bf2b7397d066e997152f88d8467cee`.

- `4-Chap4/L5-IOMultiPlexing/select_server.c`: một vòng select quản lý nhiều socket.
- `4-Chap4/L5-IOMultiPlexing/select_client.c`: chờ stdin và socket đồng thời.
- `4-Chap4/L4-MultiThreading/pthread_chatroom.c`: tổ chức vòng đời thêm/xóa client.

Bản đồ án viết lại theo yêu cầu, dùng select một luồng thay pthread và danh sách liên kết chia sẻ.
Bổ sung kiểm tra lỗi, truyền dòng CRLF, tài khoản RAM, kết bạn, chat riêng và kiểm thử.
Không sao chép nguyên tệp bên ngoài. Cây repo tham khảo chưa có LICENSE tại commit nêu trên.
Code và lộ trình được chuẩn bị với hỗ trợ công cụ; nhóm cần ghi nhận theo quy định môn học,
đọc hiểu và kiểm tra thay đổi trước khi commit bằng danh tính của mình.
