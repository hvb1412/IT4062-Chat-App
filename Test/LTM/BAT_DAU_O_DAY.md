# Bắt đầu ở đây

Đây là project Lập trình mạng C chạy trên WSL Ubuntu, nhóm 2 người.

1. Đọc README.md ở thư mục gốc.
2. Dùng commit-theo-file/README.md cho cách mỗi mốc một file: A làm server, B làm client.
3. Trong từng tuần: chép lần lượt A01…A05 thành server.c hoặc B01…B05 thành client.c
   trong repo làm bài, đọc hiểu, chạy kiểm tra, xem diff rồi mới commit/push.
4. Không đưa cả bộ 50 file lên làm một commit nếu giảng viên yêu cầu tiến độ từng phần.

## Môi trường

Mở Ubuntu trong WSL, cài công cụ nếu chưa có:

```bash
sudo apt update
sudo apt install build-essential python3
```

Đường dẫn /mnt/e/Hust/LTM trong hướng dẫn là máy người chuẩn bị.
Bạn thay bằng đường dẫn tới thư mục LTM vừa giải nén trên máy mình.
Mở VS Code ở chế độ WSL: Ubuntu rồi cài extension C/C++ trong WSL.

## Các thư mục

- commit-theo-file/: 50 file C theo từng mốc, Makefile mẫu và bộ QA cho bản cuối.
- tuan-01 … tuan-05-tong-hop/: các bản hoàn chỉnh theo tuần để tham khảo/chạy thử.
- docs/: lộ trình, cách commit và cấu hình VS Code.
- tuan-05-tong-hop/reports/: báo cáo unit coverage và tải đã chạy.

Bộ QA chép vào repo hai file nằm tại
commit-theo-file/tuan-05-tong-hop/kiem-thu/README.md.
Unit line coverage đã đo 92,92%; tổng unit/integration 95,50%.
Kết quả tải là localhost WSL, phải chạy lại nếu cần số liệu trên máy của nhóm.

Phạm vi hiện tại: tài khoản RAM, kết bạn, trạng thái và chat riêng.
Chưa chat nhóm/offline; tắt server sẽ mất tài khoản/bạn bè.
Dùng mật khẩu/tài khoản thử. Không chứa lịch sử Git hoặc commit/push tự động.
