# Nguồn tham khảo và phần áp dụng

Repo do người dùng chỉ định: [mxngocqb/IT4062](https://github.com/mxngocqb/IT4062).
Đã đọc code tại commit `a84c2a9f84bf2b7397d066e997152f88d8467cee`:

- [pthread_chatroom.c](https://github.com/mxngocqb/IT4062/blob/a84c2a9f84bf2b7397d066e997152f88d8467cee/4-Chap4/L4-MultiThreading/pthread_chatroom.c): ý tưởng add/remove client, gửi cho client khác.
- [select_server.c](https://github.com/mxngocqb/IT4062/blob/a84c2a9f84bf2b7397d066e997152f88d8467cee/4-Chap4/L5-IOMultiPlexing/select_server.c): một event loop theo dõi listener và các client.
- [select_client.c](https://github.com/mxngocqb/IT4062/blob/a84c2a9f84bf2b7397d066e997152f88d8467cee/4-Chap4/L5-IOMultiPlexing/select_client.c): select cùng stdin và socket.

Áp dụng trong src/server/main.c: add_client/remove_client quản lý vòng đời, tái sử dụng
ô đã ngắt; xây lại tập fd mỗi vòng. src/client/main.c chờ bàn phím/mạng đồng thời.
Đây là triển khai viết lại cho đồ án, không chép nguyên tệp. Cây repo ở commit trên
không có LICENSE; không đưa toàn bộ mã bên ngoài hoặc tự gán giấy phép cho mã đó.

Những chỗ cần xử lý khi chuyển ví dụ thành đồ án:

- select_server mẫu đóng fd nhưng vẫn để trong client_list, nên vòng sau có thể theo dõi fd đã đóng;
  bản đồ án đặt ô về -1, tái sử dụng và test 96 vòng kết nối/ngắt với một client còn sống.
- Không tự FD_SET socket vừa accept vào tập kết quả select cũ; đưa vào vòng kế tiếp.
- select_client mẫu khởi tạo timeout ngoài vòng lặp; bản đồ án tạo lại mỗi vòng.
- pthread_chatroom mẫu truyền địa chỉ biến socket trên stack cho thread, có nguy cơ nhận nhầm socket;
  bản đồ án dùng một luồng select nên tránh vấn đề đó, không cần mutex/danh sách liên kết chia sẻ.
- Không sao chép buffer[bytes_received]='\0' khi recv được toàn bộ sizeof(buffer).
- Dùng parser CRLF, gửi thiếu byte, hàng đợi ghi và giới hạn tài nguyên thay cho giả định send/recv trọn tin.

Không lấy broadcast room, pthread, nhóm chat hoặc quyền chủ phòng vào bản nộp vì phạm vi
hiện tại chỉ cần chat riêng và kết bạn. Tài khoản, giao thức và kiểm thử là phần bổ sung của đồ án.
