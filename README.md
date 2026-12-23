# IT4062 - Ứng dụng Chat

Bài tập lớn học phần **IT4062 - Thực hành Lập trình mạng**
Trường Công nghệ Thông tin và Truyền thông, Đại học Bách khoa Hà Nội.

---

## Mục lục

1. [Giới thiệu](#1-giới-thiệu)
2. [Thành viên nhóm](#2-thành-viên-nhóm)
3. [Chức năng của ứng dụng](#3-chức-năng-của-ứng-dụng)
4. [Công nghệ sử dụng](#4-công-nghệ-sử-dụng)
5. [Cấu trúc thư mục](#5-cấu-trúc-thư-mục)
6. [Cài đặt môi trường](#6-cài-đặt-môi-trường)
7. [Biên dịch và chạy](#7-biên-dịch-và-chạy)
8. [Giao thức giữa client và server](#8-giao-thức-giữa-client-và-server)
9. [Ghi log hoạt động](#9-ghi-log-hoạt-động)
10. [Kiểm thử](#10-kiểm-thử)
11. [Tài liệu tham khảo](#11-tài-liệu-tham-khảo)

---

## 1. Giới thiệu

Ứng dụng gồm **server** và **client dòng lệnh**, giao tiếp qua socket TCP. Nhiều
người dùng có thể kết nối vào server cùng lúc để thực hiện các thao tác sau.

- Đăng ký, đăng nhập, đăng xuất và đổi mật khẩu.
- Kết bạn, hủy kết bạn và xem trạng thái online hoặc offline của bạn bè.
- Nhắn tin riêng, nhận tin đã gửi khi offline và báo dừng cuộc trò chuyện.
- Tạo nhóm chat, mời người khác, tham gia, rời nhóm và nhắn tin trong nhóm.

Project được làm dựa trên kiến thức trong bài giảng và lecture notes của học phần
(socket TCP, các kiến trúc server - client, thiết kế giao thức tự định nghĩa).

---

## 2. Thành viên nhóm

| STT | Họ và tên | MSSV | Vai trò |
|:---:|---|---|---|
| 1 | Nguyễn Việt Anh | 20235651 | Client |
| 2 | Hoàng Văn Bình | 20235664 | Server |

---

## 3. Chức năng của ứng dụng

### 3.1. Hành vi chính

- `/friends` hiển thị danh sách bạn bè kèm trạng thái `ONLINE` hoặc `OFFLINE`,
  `/requests` hiển thị các lời mời kết bạn đã nhận. Lời mời mới hiện thành một
  dòng `[Loi moi ket ban] <tên>`. Sau khi đăng nhập, client tự báo các lời mời
  gửi tới lúc mình offline theo cùng dạng đó.
- Khi một người ngắt kết nối, bạn bè đang online nhận sự kiện `OFFLINE`. Lệnh
  `/endchat` gửi thông báo dừng cuộc trò chuyện tới người kia.
- Chủ nhóm có thể mời hoặc xóa thành viên. Người được mời chọn chấp nhận hoặc
  từ chối. Nếu chủ nhóm rời đi, thành viên còn lại có mã tài khoản nhỏ nhất nhận
  quyền chủ nhóm. Server xóa nhóm khi thành viên cuối cùng rời đi.
- Tin nhắn riêng gửi cho bạn bè offline được giao khi họ đăng nhập lại. Client
  gửi `ACK` sau khi nhận được tin để server xóa tin khỏi hộp thư chờ.

### 3.2. Bảng chức năng theo barem

| STT | Chức năng | Điểm | Triển khai |
|:---:|---|:---:|---|
| 1 | Xử lý truyền dòng | 1 | Ghép và tách thông điệp theo `CRLF` |
| 2 | Cài đặt cơ chế vào/ra socket trên server | 2 | Socket không chặn, `select()` và hàng đợi gửi |
| 3 | Đăng ký và quản lý tài khoản | 2 | `/register`, `/passwd` |
| 4 | Đăng nhập và quản lý phiên | 2 | `/login`, `/logout`, một phiên hoạt động cho mỗi tài khoản |
| 5 | Gửi lời mời kết bạn | 1 | `/add` |
| 6 | Chấp nhận hoặc từ chối lời mời kết bạn | 1 | `/accept`, `/reject`, `/requests` |
| 7 | Hủy kết bạn | 1 | `/unfriend` |
| 8 | Lấy danh sách bạn bè và trạng thái | 1 | `/friends` |
| 9 | Gửi nhận tin nhắn giữa hai người dùng | 1 | `/msg` |
| 10 | Ngắt kết nối | 1 | `/quit`, Ctrl+C, sự kiện `OFFLINE` và `/endchat` |
| 11 | Tạo nhóm chat | 1 | `/gcreate` |
| 12 | Thêm người dùng vào nhóm chat | 1 | `/ginvite`, `/gjoin`, `/greject` |
| 13 | Xóa người dùng khỏi nhóm chat | 1 | `/gkick` |
| 14 | Rời nhóm chat | 1 | `/gleave`, chuyển chủ nhóm và dọn nhóm rỗng |
| 15 | Gửi nhận thông điệp trong nhóm chat | 1 | `/gmsg` gửi tới các thành viên đang online |
| 16 | Gửi tin nhắn offline | 1 | `/msg` lưu tin riêng, giao lại khi đăng nhập và xác nhận bằng `ACK` |
| 17 | Ghi log hoạt động | 1 | `server.log` theo UTC |
| | **Tổng trọng số** | **20** | **Đã triển khai 17/17 mục** |

### 3.3. Giới hạn

- Tối đa 64 kết nối đồng thời, 100 tài khoản, 32 nhóm và 16 thành viên mỗi nhóm.
- Tên tài khoản và tên nhóm dài 3–24 ký tự, gồm chữ thường `a-z`, số `0-9` và `_`.
  Mật khẩu dài 8–128 byte và gồm một từ. Nội dung tin nhắn dài 1–1.000 byte.
- Tin riêng offline có giới hạn 32 tin cho mỗi người nhận và 256 tin toàn server.
  Tin chưa được xác nhận có thể được giao lại khi đăng nhập hoặc gọi `/fetch`.
- Tài khoản, quan hệ bạn bè, nhóm và tin đang chờ nằm trong RAM. Các dữ liệu này
  mất khi server khởi động lại. Log được ghi nối vào tệp.

---

## 4. Công nghệ sử dụng

| Thành phần | Công nghệ |
|---|---|
| Ngôn ngữ | C11 |
| Giao thức mạng | TCP/IPv4 và giao thức văn bản dùng `CRLF` |
| Trình biên dịch | GCC và Make |
| Môi trường chạy | Ubuntu / Linux (Windows dùng WSL) |
| Mô hình server | Một vòng lặp `select()` theo dõi các socket không chặn |
| Lưu trữ dữ liệu | Mảng `struct` trong RAM và tệp log văn bản |
| Công cụ kiểm thử | Python 3 `unittest`, GCC/gcov và netcat (`nc`) |

---

## 5. Cấu trúc thư mục

```text
IT4062-Chat-App/
├── server.c            # Mã nguồn server
├── client.c            # Mã nguồn client dòng lệnh
├── tests/              # Kiểm thử đơn vị, tích hợp, tải và độ phủ
├── Makefile
├── .gitignore
└── README.md
```

---

## 6. Cài đặt môi trường

Biên dịch và chạy dự án trong **Linux**, hoặc trong **Ubuntu qua WSL** trên Windows.

### Ubuntu / Linux

```bash
sudo apt update
sudo apt install build-essential python3 netcat-openbsd
```

### Windows (qua WSL)

Mở Ubuntu bằng `wsl`, rồi chạy lệnh cài đặt ở trên trong terminal Ubuntu. Nếu repo
nằm ở `F:\IT4062-Chat-App`, đường dẫn tương ứng trong WSL là `/mnt/f/IT4062-Chat-App`.

---

## 7. Biên dịch và chạy

### 7.1. Tải code về

```bash
git clone https://github.com/hvb1412/IT4062-Chat-App.git
cd IT4062-Chat-App
```

### 7.2. Biên dịch

```bash
make -B          # Biên dịch lại cả server và client từ mã nguồn hiện tại
```

Có thể biên dịch trực tiếp bằng GCC.

```bash
gcc -std=c11 -Wall -Wextra -Wpedantic -Werror -g server.c -o server
gcc -std=c11 -Wall -Wextra -Wpedantic -Werror -g client.c -o client
```

`make clean` xóa hai tệp thực thi `server` và `client`.

### 7.3. Chạy

Chạy server trong terminal thứ nhất. Server lắng nghe ở cổng TCP **8080**.

```bash
./server
```

Mở một terminal khác cho mỗi client. Khi chạy client trên cùng máy với server,
dùng địa chỉ `127.0.0.1`.

```bash
./client 127.0.0.1 8080
```

Client nhận thêm thời gian chờ kết nối tùy chọn từ 1–30 giây, mặc định 5 giây.
Ví dụ `./client 127.0.0.1 8080 10` chờ tối đa 10 giây. Gõ `/help` để xem lệnh,
`/status` để xem phiên hiện tại, và `/quit` để thoát.
Khi chạy trong terminal, client hiện dấu nhắc `> ` ở đầu mỗi dòng nhập để phân
biệt lệnh đã gõ với tin nhắn và phản hồi in ra.

### 7.4. Test nhanh server bằng netcat

Có thể dùng netcat để gửi hai lệnh giao thức và kiểm tra phản hồi `200 PONG`
và `200 BYE`.

```bash
printf 'PING\r\nQUIT\r\n' | nc 127.0.0.1 8080
```

### 7.5. Demo với hai client

Mở hai client và thực hiện lần lượt các bước trong bảng.

| Bước | Client Alice | Client Bobby |
|---:|---|---|
| 1 | `/register alice password123`, rồi `/login alice password123` | `/register bobby password123`, rồi `/login bobby password123` |
| 2 | `/add bobby` | `/accept alice` |
| 3 | `/msg bobby Chào bạn` | Quan sát tin nhắn riêng đến |
| 4 | `/gcreate nhom_ltm`, rồi `/ginvite nhom_ltm bobby` | `/gjoin nhom_ltm` |
| 5 | `/gmsg nhom_ltm Chào nhóm` | Quan sát tin nhắn nhóm đến |
| 6 | Đợi Bobby đăng xuất, rồi gõ `/msg bobby Tin gửi khi offline` | `/logout` |
| 7 | Quan sát `200 QUEUED <id>` từ lần gửi trước | `/login bobby password123` để nhận tin và xác nhận tự động |

---

## 8. Giao thức giữa client và server

Mỗi thông điệp là một dòng văn bản tối đa 4.096 byte nội dung, kết thúc bằng
`CRLF` (`\r\n`). Client chuyển lệnh có dấu `/` thành tên lệnh in hoa trên dây.
Ví dụ `/msg bobby Chào bạn` được gửi dưới dạng `MSG bobby Chào bạn`.

| Lệnh giao thức | Công dụng |
|---|---|
| `REGISTER <tên> <mật-khẩu>`, `LOGIN <tên> <mật-khẩu>`, `LOGOUT`, `PASSWD <cũ> <mới>` | Quản lý tài khoản và phiên |
| `ADD <tên>`, `REQUESTS`, `ACCEPT <tên>`, `REJECT <tên>`, `UNFRIEND <tên>`, `FRIENDS` | Quản lý lời mời và danh sách bạn bè |
| `MSG <tên> <nội-dung>`, `ENDCHAT <tên>` | Gửi tin riêng và thông báo dừng chat |
| `GCREATE <nhóm>`, `GROUPS`, `GMEMBERS <nhóm>` | Tạo, xem nhóm và xem thành viên |
| `GINVITE <nhóm> <tên>`, `GJOIN <nhóm>`, `GREJECT <nhóm>`, `GKICK <nhóm> <tên>`, `GLEAVE <nhóm>` | Mời, tham gia, từ chối, xóa thành viên hoặc rời nhóm |
| `GMSG <nhóm> <nội-dung>` | Gửi tin nhóm tới thành viên đang online |
| `INBOX`, `FETCH`, `ACK <id>` | Xem số tin offline chưa xác nhận, yêu cầu giao lại và xác nhận đã nhận |
| `PING`, `ECHO <nội-dung>`, `QUIT` | Kiểm tra kết nối, yêu cầu phản hồi và thoát |
| `JOIN <nickname>`, `WHO`, `PMSG <nickname> <nội-dung>` | Chế độ chat bằng nickname tạm |

- `200` báo thành công, theo quy ước mã trạng thái của HTTP. `400`, `401`, `403`, `404` và `409` báo các lỗi như sai
  cú pháp, thiếu phiên, thiếu quyền, thiếu đối tượng hoặc xung đột trạng thái.
  `503` báo hàng đợi người nhận bị đầy. `507` báo đã chạm một giới hạn của server,
  chẳng hạn số thành viên trong nhóm hoặc số tin nhắn chờ.
- Các dòng `ITEM` thuộc một danh sách. Server kết thúc danh sách bằng `200 END`.
- Server gửi thông báo chủ động bằng dòng `EVENT`, chẳng hạn `EVENT DM`,
  `EVENT GROUP_MSG`, `EVENT ONLINE`, `EVENT OFFLINE` và `EVENT CHAT_ENDED`.
- Khi lưu tin offline, server trả `200 QUEUED <id>`. Khi người nhận online,
  server giao tin chờ bằng `EVENT OFFLINE_MSG <id> <người-gửi> <nội-dung>`.
  `ACK <id>` xác nhận client đã nhận thông điệp.

---

## 9. Ghi log hoạt động

Server ghi nối các sự kiện vào `server.log` trong thư mục chạy. Có thể chọn tệp
khác bằng biến môi trường `CHAT_LOG`, ví dụ `CHAT_LOG=demo.log ./server`.
Mỗi dòng chỉ chứa thời gian UTC, loại sự kiện, mã socket và tên tài khoản.

```text
2026-12-21T03:00:00Z event=LOGIN fd=5 user=alice
```

## 10. Kiểm thử

```bash
make test        # Kiểm thử đơn vị, tích hợp TCP và đo độ phủ
make load-test   # Kiểm thử tải
```

Kết quả biên dịch phục vụ kiểm thử nằm trong `build/`. Xem độ phủ trong
`reports/COVERAGE.md` và kết quả từng ca tích hợp trong
`reports/integration-test.log`. Kết quả kiểm thử tải hiện trên terminal và được lưu trong `reports/load.json`.

## 11. Tài liệu tham khảo

Nhóm lưu tài liệu học phần và mã mẫu trong hai thư mục cục bộ `Report/` và `Test/`.

- Lecture notes của học phần IT4062 trong `Report/0-Docs/`.
- Bài thực hành mô hình `select()` trong `Report/3-Chap3/L5-IOMultiPlexing/`.
- Mã mẫu theo từng mốc của đồ án trong `Test/LTM/commit-theo-file/`.
