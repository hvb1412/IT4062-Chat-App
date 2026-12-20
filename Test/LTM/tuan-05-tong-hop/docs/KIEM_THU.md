# Unit test, coverage và khả năng chịu tải

Phạm vi hiện tại: tài khoản RAM, kết bạn, trạng thái và chat riêng. Chưa nhóm/offline.
Bộ kiểm thử chính chạy trên **đúng hai file đơn cuối cùng dùng để commit/nộp**:

- `commit-theo-file/tuan-05-tong-hop/nguoi-a/A05-server.c`
- `commit-theo-file/tuan-05-tong-hop/nguoi-b/B05-client.c`

Không dùng bản modular để thay thế phép đo của hai file này. Báo cáo ghi SHA-256 của
mã đã đo. Nếu chép bộ kiểm thử vào repo có `server.c`, `client.c`, các script tự đo
hai file trong repo đó, không quay về snapshot mẫu.

## Chạy trong WSL Ubuntu

```bash
cd /mnt/e/Hust/LTM/tuan-05-tong-hop
make unit-test
make coverage
make load-test
```

Hoặc `make check` để chạy coverage và test tải. Cần GCC/gcov/make/Python 3,
không cần pytest, gcovr, lcov, SQLite hoặc OpenSSL.

## Unit test và coverage

- `tests/unit_server.c`: gọi trực tiếp mã server, 56 kiểm tra lệnh cùng các ca biên,
  buffer, cổng, tài khoản, quyền kết bạn/chat, timeout và lỗi socket.
- `tests/unit_client.c`: gọi trực tiếp mã client, kiểm tra cú pháp, event, danh tính,
  giới hạn buffer, kết nối, stdin/socket, EOF và đường lỗi.
- Hai test C cũ `test_stream.c`, `test_net.c` được chạy trong unit server: chia/gộp CRLF,
  dữ liệu sai/quá dài, partial write thật, EAGAIN và đóng peer.
- GCC linker `--wrap` giả lập có kiểm soát lỗi syscall và sự kiện select để chạy
  các nhánh khó tái hiện. Lệnh sản phẩm vẫn là code thật được include vào unit,
  không viết lại thuật toán để test một bản sao.
- `make coverage` còn chạy 31 test tích hợp trên binary C được instrument.
- Đo bằng `gcc --coverage -O0` và gcov JSON. Chỉ tính mã sản phẩm server/client,
  không tính test, Python hay header hệ thống. **Không loại main() hoặc dòng lỗi.**
- Ngưỡng là **line coverage toàn bộ hai file >90%**. Script kiểm tra cả unit riêng
  và tổng hợp; không đạt thì trả exit code khác 0. Không đánh đồng line coverage
  với branch coverage; cả hai được báo cáo riêng. Ngưỡng không yêu cầu >90% từng file.

Đọc [COVERAGE.md](../reports/COVERAGE.md), [coverage.json](../reports/coverage.json),
hoặc mở [coverage.html](../reports/coverage.html) để xem từng dòng xanh/đỏ của unit test.
Log các nhánh lỗi giả lập có thể có thông báo lỗi; kết quả pass/fail do assertion và
exit code quyết định. Coverage cao không chứng minh không còn lỗi hoặc mọi nhánh đã được thử.

## Bài test tải

`tests/load_test.py` build server riêng ở `-O2`, chạy server/client thật qua TCP localhost:

1. PING ở 1, 8, 16, 32, 64 client đồng thời.
2. Một client giữ frame dang dở và 8 client hoạt động bình thường.
3. 16 cặp chat, đăng ký/đăng nhập/kết bạn thật; kiểm tra nội dung và người gửi của mỗi tin.
4. Giữ 64 client, thêm kết nối thứ 65: phải bị từ chối và 64 client cũ vẫn hoạt động.

Mỗi kịch bản tải chạy ít nhất 5 giây và đủ số yêu cầu tối thiểu; capacity là phép thử
giới hạn tài nguyên, không phải lỗi cần cộng vào tỷ lệ lỗi của yêu cầu được phục vụ.
Setup tài khoản/kết bạn nằm ngoài khoảng đo throughput tin nhắn.

Tiêu chí mặc định: không lỗi, p95 <250 ms, không sập server, từ chối quá tải đúng cách.
Ghi thông lượng, p50/p95/p99, số yêu cầu/lỗi, CPU server và RSS lấy mẫu mỗi 50 ms.

```bash
# Smoke test nhanh, không dùng thay kết quả chịu tải liên tục:
python3 tests/load_test.py --duration 0 --requests 200

# Chạy lâu hơn để khảo sát độ ổn định:
python3 tests/load_test.py --duration 30 --requests 1000
```

Đọc [LOAD.md](../reports/LOAD.md) và [load.json](../reports/load.json).
Kết quả là đo trên localhost WSL, máy chạy cả client và server. Không suy ra năng lực
production/LAN/Internet hoặc số client vượt thiết kế 64 kết nối. Cần chạy lại trên
máy bảo vệ; không sửa số liệu trong JSON để đạt ngưỡng.

## Đưa kiểm thử vào repo làm bài

Xem `commit-theo-file/tuan-05-tong-hop/kiem-thu/README.md`. Chép bộ test ở tuần cuối,
giữ server.c/client.c đang làm; không cần chép cả 50 snapshot vào repo nộp.
Các file test là thay đổi code thực tế, có thể đưa vào commit kiểm thử riêng khi nhóm đã chạy và hiểu chúng.
