# Tuần 5 — Tổng hợp và kiểm tra độ ổn định

Đã bổ sung [unit test, coverage >90% và bài test tải](docs/KIEM_THU.md).
Chạy `make unit-test`, `make coverage`, `make load-test`; báo cáo trong `reports/`.

**Muốn mỗi commit một file:** xem [10 file phiên bản tuần 5](../commit-theo-file/tuan-05-tong-hop/README.md). File đơn dùng hướng dẫn build riêng, không liên kết lại với module của bản này.


Ôn Chương 3–4; Chương 5 là phần tùy chọn khi đã học. Lịch tương lai là dự kiến, điều chỉnh theo tiến độ lớp.
Bản này tự build, không cần code từ folder khác và không cần SQLite/OpenSSL.

```bash
sudo apt install build-essential python3
cd /mnt/e/Hust/LTM/tuan-05-tong-hop
make
./build/server 127.0.0.1 5000
```

Terminal Ubuntu khác, cùng thư mục: `./build/client 127.0.0.1 5000`.
Nhập /help hoặc /status; chạy demo tài khoản, kết bạn và chat riêng. Dữ liệu chỉ trong RAM.

Kiểm tra: `make test` — 31 test Python, test parser C và test socket C đã đạt.
GCC bật C11, -Wall -Wextra -Wpedantic -Werror. Không tạo commit/push tự động.

- [Kiến thức/lộ trình](../docs/LO_TRINH_HOC.md)
- [Kế hoạch](docs/KE_HOACH.md), [10 mốc commit code](docs/COMMIT_CODE.md)
- [5 mốc A](docs/NGUOI_A.md), [5 mốc B](docs/NGUOI_B.md)
- [Quy ước truyền dữ liệu](docs/GIAO_THUC.md)
- [Nguồn tham khảo](docs/NGUON_THAM_KHAO.md)
