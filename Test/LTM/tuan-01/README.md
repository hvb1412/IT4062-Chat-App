# Tuần 1 — TCP echo bằng select

**Muốn mỗi commit một file:** xem [10 file phiên bản tuần 1](../commit-theo-file/tuan-01/README.md). File đơn dùng hướng dẫn build riêng, không liên kết lại với module của bản này.


Chương 2–3: socket, select và stdin/socket. Lịch tương lai là dự kiến, điều chỉnh theo tiến độ lớp.
Bản này tự build, không cần code từ folder khác và không cần SQLite/OpenSSL.

```bash
sudo apt install build-essential python3
cd /mnt/e/Hust/LTM/tuan-01
make
./build/server 127.0.0.1 5000
```

Terminal Ubuntu khác, cùng thư mục: `./build/client 127.0.0.1 5000`.
Nhập văn bản bất kỳ để xem echo; Ctrl+D đóng chiều gửi. Chưa có /ping hay /quit.

Kiểm tra: `make test` — 5 test Python đã đạt.
GCC bật C11, -Wall -Wextra -Wpedantic -Werror. Không tạo commit/push tự động.

- [Kiến thức/lộ trình](../docs/LO_TRINH_HOC.md)
- [Kế hoạch](docs/KE_HOACH.md), [10 mốc commit code](docs/COMMIT_CODE.md)
- [5 mốc A](docs/NGUOI_A.md), [5 mốc B](docs/NGUOI_B.md)
- [Quy ước truyền dữ liệu](docs/GIAO_THUC.md)
- [Nguồn tham khảo](docs/NGUON_THAM_KHAO.md)
