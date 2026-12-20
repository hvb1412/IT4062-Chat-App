# Mỗi mốc một file C, chép về tên cố định trước khi commit

Đã có **50 file C** cho 5 tuần: mỗi tuần A có 5 file server, B có 5 file client.
Đây là các phiên bản mẫu tăng dần đã chuẩn bị để học/kiểm tra/tích hợp, chưa phải lịch sử Git.
Mỗi file tự chứa code cần thiết, không cần chép net.h/stream.h hoặc liên kết module C khác.
Các phần từ nhiều module được gộp vào một file nên bản cuối dài hơn mẫu ban đầu.
Mọi file đã sắp xếp cùng thứ tự: thư viện ở đầu, hằng số, struct/typedef,
khai báo hàm, biến dùng chung, các hàm xử lý và cuối cùng là main().

```text
commit-theo-file/
  tuan-01/nguoi-a/A01-server.c ... A05-server.c
  tuan-01/nguoi-b/B01-client.c ... B05-client.c
  tuan-02/...
  tuan-03/...
  tuan-04/...
  tuan-05-tong-hop/...
  nen-repo/                 # Makefile, gitignore, cấu hình VS Code
```

## Nguyên tắc sử dụng

- **Chép file phiên bản**, giữ lại file mẫu; trong repo nộp luôn dùng `server.c` và `client.c`.
- A chép A01 thành server.c, đọc hiểu/chạy thử/xem diff rồi commit. Tới A02 lại chép đè server.c.
- B làm tương tự với B01...B05 thành client.c, trong bản clone của B.
- Mỗi tuần đi lần lượt 01 → 05; tuần sau bắt đầu từ bản 05 của tuần trước.
- Mỗi người dùng tài khoản/danh tính Git của mình. Trước khi chép bước mới, commit hoặc cất riêng
  thay đổi đang làm và pull các commit của bạn cùng nhóm; thao tác chép đè có thể mất sửa đổi chưa lưu.
- Giảng viên xem lịch sử cùng một server.c/client.c và diff chức năng giữa từng commit.
  Chỉ push các commit đã tạo; push không tự gom file chưa commit trong máy.

## Tạo repo làm bài riêng

Ví dụ repo làm bài nằm ở `LTM/lam-bai`, cùng cấp với thư mục tài liệu `commit-theo-file`.
Nếu nhóm đã có repo thì clone repo nhóm vào đó. Nếu chưa có, tạo thư mục/repo trống như sau:

```bash
cd /mnt/e/Hust/LTM
mkdir -p lam-bai
cp -r commit-theo-file/nen-repo/. lam-bai/
cp commit-theo-file/tuan-01/nguoi-a/A01-server.c lam-bai/server.c
cd lam-bai
git init -b main
make server
```

A01 đợi nhận một kết nối rồi thoát, chưa echo. Dùng B01 để thử kết nối.
Sau khi đọc hiểu và kiểm tra, A tạo commit đầu:

```bash
git add server.c Makefile .gitignore .vscode docs/NGUON_THAM_KHAO.md
git diff --cached
git commit -m "feat: tạo TCP server và nhận kết nối"
```

Thêm remote của **nhóm bạn**, thay URL minh họa dưới đây bằng URL thật:

```bash
git remote add origin https://github.com/TEN_NHOM/REPO.git
git push -u origin main
```

Không đưa thư mục chứa cả 50 file vào repo làm bài để tạo một commit lớn.
Makefile và cấu hình chỉ cần thêm lúc đầu; những commit sau tập trung vào server.c/client.c.

## Ví dụ commit A02, vẫn trên cùng server.c

Tại thư mục `lam-bai`, khi đã xong/commit bước trước và đã có code mới của B trên remote:

```bash
git pull --ff-only
cp ../commit-theo-file/tuan-01/nguoi-a/A02-server.c server.c
make server
git diff -- server.c
```

Chạy server: `./server 127.0.0.1 5000`. Dùng B02 hoặc B03 để kiểm tra echo.
Sau đó:

```bash
git add server.c
git diff --cached
git commit -m "feat: thêm nhận dữ liệu và echo cho client"
git push
```

Giảng viên mở commit này sẽ thấy phần thêm recv/send so với A01, không phải một file giống hệt.
Các mốc sau làm tương tự, chọn message đúng chức năng trong README của tuần.

## Ví dụ phần của B

B clone repo chung về máy B. Tại bản clone của B, chép file B01-client.c từ bộ tài liệu
đã chia sẻ vào tên `client.c`. Ví dụ nếu bộ tài liệu cũng ở thư mục LTM cùng cấp lam-bai:

```bash
git pull --ff-only
cp ../commit-theo-file/tuan-01/nguoi-b/B01-client.c client.c
make client
./client 127.0.0.1 5000
git add client.c
git diff --cached
git commit -m "feat: kết nối TCP client tới server"
git push
```

A và B phải thống nhất nhánh và tích hợp code trước các bước phụ thuộc nhau.
Không dùng chung một bản clone rồi đổi tên tác giả để đại diện cho hai thành viên.
Nếu dùng PR và giảng viên đếm trên main, tránh squash cả 5 commit thành một.

## Thứ tự và chức năng mỗi tuần

- [Tuần 1 — socket và select](tuan-01/README.md)
- [Tuần 2 — truyền dòng/non-blocking](tuan-02/README.md)
- [Tuần 3 — giao thức và nickname](tuan-03/README.md)
- [Tuần 4 — tài khoản, kết bạn và chat riêng](tuan-04/README.md)
- [Tuần 5 — bản tổng hợp và độ ổn định](tuan-05-tong-hop/README.md)

Tuần 2 A01/A02 và B01 còn chạy byte echo, chỉ thêm hàm nền tảng; từ A03/B02 chuyển sang frame CRLF.
Các hàm nền tảng là code thực có thể kiểm tra riêng, không phải đổi thông báo để đủ commit.
Tuần 3 chưa có mật khẩu; tuần 4–5 có dữ liệu RAM, mất khi server tắt. Không nhóm/offline/TLS.
Chỉ dùng tài khoản/mật khẩu giả. Lưu trữ bền và hash là phần mở rộng sau khi học/thống nhất với giảng viên.

Đã compile cả 50 file bằng GCC C11 với cảnh báo coi là lỗi, kiểm tra hành vi theo từng mốc;
cặp A05/B05 tuần cuối vượt qua 31 test hồi quy. Các bản đầu chưa có chức năng của mốc sau.
Snapshot không tự chứng minh tác giả; nhóm cần hiểu, kiểm tra và trình bày được phần đã tích hợp.
