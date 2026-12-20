# Đồ án chat C — phát triển theo tiến độ học

**Kiểm thử bản cuối:** [unit test/coverage và chịu tải](tuan-05-tong-hop/docs/KIEM_THU.md).
Phạm vi vẫn là tài khoản, kết bạn và chat riêng; chưa thêm nhóm/offline.

**Cách làm mới: mỗi commit một file** — [mở bộ 50 file C cho 5 tuần](commit-theo-file/README.md). Chép một file phiên bản về server.c/client.c trong repo làm bài, chạy thử rồi commit.


Hiện lớp đã học đến select() trong Chương 3. Lộ trình 5 tuần bên dưới là dự kiến;
mỗi tuần có phiên bản độc lập và 5 mốc commit code/người, không tính docs thay code.

| Tuần | Mục tiêu code | Kiến thức |
|---|---|---|
| 1 | TCP echo bằng select | Chương 2–3: socket, select và stdin/socket |
| 2 | Xử lý luồng TCP và non-blocking | Củng cố Chương 3: buffer, non-blocking, đọc/ghi thiếu byte |
| 3 | Giao thức chat và nickname tạm | Chương 4, dự kiến: lệnh, phản hồi, sự kiện và phiên JOIN |
| 4 | Tài khoản, kết bạn và chat riêng trong RAM | Áp dụng Chương 4 cùng kiến thức C: struct, mảng và trạng thái phiên |
| 5 | Tổng hợp và kiểm tra độ ổn định | Ôn Chương 3–4; Chương 5 là phần tùy chọn khi đã học |

Các folder: [tuần 1](tuan-01/README.md), [tuần 2](tuan-02/README.md),
[tuần 3](tuan-03/README.md), [tuần 4](tuan-04/README.md),
[tuần 5 — tổng hợp](tuan-05-tong-hop/README.md).

## Chạy trên WSL Ubuntu

Nếu VS Code báo không tìm thấy `net.h`, xem [cấu hình VS Code trong WSL](docs/VS_CODE_WSL.md).

```bash
sudo apt install build-essential python3
cd /mnt/e/Hust/LTM/tuan-01
make
./build/server 127.0.0.1 5000
```

Terminal khác cùng folder: `./build/client 127.0.0.1 5000`.
Tuần 1 chỉ echo byte; dùng Ctrl+D để dừng gửi. Hướng dẫn từng tuần nằm trong README riêng.
Kiểm tra từng tuần từ gốc bằng `make -C tuan-01 test`, thay tên thư mục tương ứng.
Tuần cuối dùng `make -C tuan-05-tong-hop check` để chạy coverage và test tải.

## Phạm vi và giới hạn

Nếu chưa biết chia commit khi mỗi bên chỉ có một `main.c`, xem
[cách commit từng phần](docs/CACH_COMMIT_TUNG_PHAN.md) và
[50 file phiên bản cho cả 5 tuần](commit-theo-file/README.md).

Tuần 4–5 có tài khoản, kết bạn và chat riêng online; không nhóm/tin offline.
Không bắt buộc Chương 5, SQLite, OpenSSL hoặc PBKDF2 trong bản mặc định.
Để tập trung giao thức, tài khoản/bạn bè/mật khẩu giả lưu trong RAM, mất khi server tắt.
Mật khẩu còn truyền rõ và chưa hash: chỉ dùng dữ liệu thử, chưa phải ứng dụng thực tế.
Đây là giới hạn chức năng được ghi rõ, không khẳng định RAM tương đương lưu trữ bền.

- [Lộ trình học và điều kiện chuyển tuần](docs/LO_TRINH_HOC.md)
- [Phân công 50 mốc commit code](docs/KE_HOACH.md)
- [Demo bản cuối](tuan-05-tong-hop/docs/DEMO.md)
- [Phạm vi hướng đến 10 điểm](tuan-05-tong-hop/docs/TONG_HOP.md)

Code đã chuẩn bị, chưa tạo Git repository/commit/push. Mỗi người tự review, kiểm tra
và commit bằng danh tính của mình; không gom cả 5 tuần nếu chỉ định đưa một mốc lên Git.
