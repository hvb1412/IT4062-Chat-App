# Bộ kiểm thử đi kèm hai file server.c/client.c

Áp dụng cho bản cuối A05/B05 tuần 5: tài khoản RAM, kết bạn, trạng thái, chat riêng.
Nhóm và offline sẽ bổ sung sau. Không chép bộ test này vào commit đầu tuần 1;
các test logic ứng dụng cần đầy đủ API của bản cuối để biên dịch.

## Chép vào repo làm bài

Đứng trong repo `lam-bai`, đang có server.c/client.c phiên bản cuối:

```bash
cp -r ../commit-theo-file/tuan-05-tong-hop/kiem-thu/tests .
cp ../commit-theo-file/tuan-05-tong-hop/kiem-thu/Makefile Makefile
make unit-test
make coverage
make load-test
```

Nếu Makefile đã được nhóm chỉnh riêng, tích hợp các target kiểm thử thay vì chép đè.
Các script ưu tiên đọc server.c/client.c trong repo này. Không phụ thuộc đường dẫn
các snapshot ở máy người chuẩn bị. GCC, gcov, make, Python 3 có trong môi trường Ubuntu.

- `make unit-test`: chỉ unit C; yêu cầu line coverage toàn bộ hai file >90%.
- `make coverage` hoặc `make test`: unit + 31 test tích hợp; kiểm tra ngưỡng unit riêng và tổng hợp.
- `make load-test`: tải thực qua TCP, ít nhất 5 giây/kịch bản, 1–64 client và 16 cặp chat.
- `make check`: coverage rồi tải.

Kết quả tự sinh trong reports/: COVERAGE.md, coverage.json, coverage.html,
LOAD.md, load.json. Build/gcov/log không cần đưa lên Git. Mỗi báo cáo ghi thời điểm,
nguồn SHA-256 và môi trường/metric để giảng viên đối chiếu đúng code đã chạy.

Coverage >90% ở đây là **line coverage chung của mã C**, không phải branch coverage
hoặc yêu cầu từng file đều >90%. Không loại main()/đường lỗi và không tính mã test vào mẫu số.
Các báo cáo mẫu trong reports/ là kết quả đã chạy trên WSL localhost, không phải cam kết
thông lượng ở máy khác. Hãy chạy lại trên máy của nhóm và giữ kết quả thực tế.

Các syscall được giả lập lỗi bằng GCC --wrap trong unit test; test tải dùng binary
thật không có wrapper. Unit có log lỗi cố ý; assertion/exit code quyết định pass/fail.
