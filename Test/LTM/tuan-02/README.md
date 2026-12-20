# Tuần 2 — Xử lý luồng TCP và non-blocking

**Muốn mỗi commit một file:** xem [10 file phiên bản tuần 2](../commit-theo-file/tuan-02/README.md). File đơn dùng hướng dẫn build riêng, không liên kết lại với module của bản này.


Củng cố Chương 3: buffer, non-blocking, đọc/ghi thiếu byte. Lịch tương lai là dự kiến, điều chỉnh theo tiến độ lớp.
Bản này tự build, không cần code từ folder khác và không cần SQLite/OpenSSL.

```bash
sudo apt install build-essential python3
cd /mnt/e/Hust/LTM/tuan-02
make
./build/server 127.0.0.1 5000
```

Terminal Ubuntu khác, cùng thư mục: `./build/client 127.0.0.1 5000`.
Nhập /ping hoặc /quit. Chưa có JOIN, tài khoản hoặc chat.

Kiểm tra: `make test` — 10 test Python, test parser C đã đạt.
GCC bật C11, -Wall -Wextra -Wpedantic -Werror. Không tạo commit/push tự động.

- [Kiến thức/lộ trình](../docs/LO_TRINH_HOC.md)
- [Kế hoạch](docs/KE_HOACH.md), [10 mốc commit code](docs/COMMIT_CODE.md)
- [5 mốc A](docs/NGUOI_A.md), [5 mốc B](docs/NGUOI_B.md)
- [Quy ước truyền dữ liệu](docs/GIAO_THUC.md)
- [Nguồn tham khảo](docs/NGUON_THAM_KHAO.md)
