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
10. [Phân công công việc](#10-phân-công-công-việc)
11. [Tài liệu tham khảo](#11-tài-liệu-tham-khảo)

---

## 1. Giới thiệu

Đây là ứng dụng chat gồm hai phần: **server** và **client**, giao tiếp với nhau qua
socket TCP. Nhiều người dùng có thể kết nối vào server cùng lúc để:

- Đăng ký tài khoản, đăng nhập.
- Kết bạn và xem danh sách bạn bè đang online.
- Nhắn tin riêng giữa hai người.
- Tạo nhóm chat, mời người khác vào nhóm và nhắn tin trong nhóm.

Project được làm dựa trên kiến thức trong bài giảng và lecture notes của học phần
(socket TCP, các kiến trúc server - client, thiết kế giao thức tự định nghĩa).

---

## 2. Thành viên nhóm

| STT | Họ và tên | MSSV | Vai trò |
|:---:|---|---|---|
| 1 | Nguyễn Việt Anh | 20235651 | (điền vai trò) |
| 2 | Hoàng Văn Bình | 20235664 | (điền vai trò) |

---

## 3. Chức năng của ứng dụng

### 3.1. Mô tả theo đề bài

1. Khi một user đăng nhập thành công, server trả về danh sách các bạn bè khác đang online.
2. User gửi và nhận tin nhắn.
3. Khi một trong hai user ngắt kết nối hoặc yêu cầu dừng cuộc trò chuyện, server thông báo
   cho bên còn lại biết.
4. Tạo nhóm chat:
   - User tạo nhóm chat.
   - User gửi yêu cầu mời tham gia nhóm tới các user khác.
   - User tham gia và rời nhóm chat.
   - User gửi tin nhắn tới nhóm.

### 3.2. Bảng chức năng theo barem

Cột "Trạng thái" dùng để cả nhóm theo dõi tiến độ. Khi làm xong thì sửa lại thành
"Xong", đang làm thì ghi "Đang làm".

| STT | Chức năng | Điểm | Trạng thái | Người làm |
|:---:|---|:---:|---|---|
| 1 | Xử lý truyền dòng | 1 | Chưa làm | |
| 2 | Cài đặt cơ chế vào/ra socket trên server | 2 | Chưa làm | |
| 3 | Đăng ký và quản lý tài khoản | 2 | Chưa làm | |
| 4 | Đăng nhập và quản lý phiên | 2 | Chưa làm | |
| 5 | Gửi lời mời kết bạn | 1 | Chưa làm | |
| 6 | Chấp nhận / từ chối lời mời kết bạn | 1 | Chưa làm | |
| 7 | Hủy kết bạn | 1 | Chưa làm | |
| 8 | Lấy danh sách bạn bè và trạng thái | 1 | Chưa làm | |
| 9 | Gửi nhận tin nhắn giữa 2 người dùng | 1 | Chưa làm | |
| 10 | Ngắt kết nối | 1 | Chưa làm | |
| 11 | Tạo nhóm chat | 1 | Chưa làm | |
| 12 | Thêm người dùng khác vào nhóm chat | 1 | Chưa làm | |
| 13 | Xóa người dùng ra khỏi nhóm chat | 1 | Chưa làm | |
| 14 | Rời nhóm chat | 1 | Chưa làm | |
| 15 | Gửi nhận thông điệp trong nhóm chat | 1 | Chưa làm | |
| 16 | Gửi tin nhắn offline | 1 | Chưa làm | |
| 17 | Ghi log hoạt động | 1 | Chưa làm | |
|  | **Tổng** | **20** | | |

### 3.3. Giải thích ngắn một số chức năng

- **Xử lý truyền dòng**: TCP là giao thức hướng dòng (stream), nên một lần `recv()` có thể
  nhận thiếu hoặc nhận dính nhiều tin nhắn. Chương trình phải tự tách từng thông điệp
  hoàn chỉnh ra khỏi dòng dữ liệu nhận được.
- **Quản lý phiên**: server biết socket nào đang ứng với user nào, user nào đang online,
  và xử lý đúng khi một user đăng nhập hoặc ngắt kết nối.
- **Tin nhắn offline**: nếu người nhận chưa online, server lưu tin nhắn lại và gửi cho người
  đó khi họ đăng nhập.

---

## 4. Công nghệ sử dụng

| Thành phần | Công nghệ |
|---|---|
| Ngôn ngữ | C |
| Giao thức mạng | Socket TCP (Socket API trên Linux) |
| Trình biên dịch | gcc, dùng `make` để biên dịch |
| Môi trường chạy | Ubuntu / Linux (Windows dùng WSL) |
| Mô hình server | (điền: select / poll / đa luồng / đa tiến trình, và lý do chọn) |
| Lưu trữ dữ liệu | (điền: file text / file nhị phân / khác) |
| Công cụ test | netcat (`nc`) |

---

## 5. Cấu trúc thư mục

Đây là cấu trúc dự kiến, nhóm sửa lại cho khớp với thực tế khi code.

```
it4062-chat-app/
├── server/             # mã nguồn phía server
├── client/             # mã nguồn phía client
├── common/             # phần dùng chung (định nghĩa giao thức, hàm tiện ích)
├── data/               # dữ liệu chạy thử (tài khoản, tin nhắn offline), không đưa lên git
├── logs/               # file log của server, không đưa lên git
├── docs/               # tài liệu: mô tả giao thức, báo cáo
├── Makefile
├── .gitignore
└── README.md
```

---

## 6. Cài đặt môi trường

Project phải biên dịch và chạy trên **Linux**, không dùng trình dịch của Windows.

### Ubuntu / Linux

```bash
sudo apt update
sudo apt install build-essential      # gcc, make
sudo apt install gdb                  # trình gỡ lỗi
sudo apt install netcat-openbsd       # nc, dùng để test server
```

### Windows (qua WSL)

1. Bật tính năng **Windows Subsystem for Linux** trong Windows Features.
2. Cài **Ubuntu** từ Microsoft Store.
3. Mở Terminal, gõ `wsl` để vào Ubuntu.
4. Làm tiếp các lệnh của phần Ubuntu ở trên, bên trong WSL.

### Kiểm tra đã cài thành công chưa

```bash
gcc -v && make -v && gdb -v
```

---

## 7. Biên dịch và chạy

### 7.1. Tải code về

```bash
git clone <đường dẫn repo của nhóm>
cd it4062-chat-app
```

### 7.2. Biên dịch

```bash
make            # biên dịch cả server và client
make clean      # xóa các file đã biên dịch
```

Nếu không dùng Makefile, có thể biên dịch tay (ví dụ):

```bash
gcc -Wall -Wextra -g -o server server/*.c common/*.c -pthread
gcc -Wall -Wextra -g -o client client/*.c common/*.c -pthread
```

Các cờ hay dùng:

| Cờ | Ý nghĩa |
|---|---|
| `-Wall -Wextra` | bật cảnh báo, nên sửa hết cảnh báo |
| `-g` | thêm thông tin để debug bằng gdb |
| `-pthread` | cần khi dùng thread |
| `-o tên` | đặt tên file chạy |

### 7.3. Chạy

Mở một terminal chạy server trước:

```bash
./server <cổng>
# ví dụ: ./server 9000
```

Mở thêm các terminal khác để chạy client (mỗi client là một người dùng):

```bash
./client <địa chỉ IP server> <cổng>
# ví dụ: ./client 127.0.0.1 9000
```

Cách chạy trên (tham số dòng lệnh) là dự kiến, nhóm cập nhật lại nếu làm khác.

### 7.4. Test nhanh server bằng netcat

Có thể dùng netcat để đóng vai client khi chưa viết xong client:

```bash
nc -v 127.0.0.1 9000
```

Sau đó gõ các lệnh theo giao thức của nhóm (xem mục 8).

---

## 8. Giao thức giữa client và server

Giao thức do nhóm tự thiết kế, dạng text, mỗi thông điệp kết thúc bằng ký tự xuống dòng.

Nhóm cần mô tả đầy đủ ở file `docs/protocol.md`, gồm:

- Danh sách lệnh client gửi lên server (đăng ký, đăng nhập, kết bạn, nhắn tin, tạo nhóm...).
- Các mã phản hồi của server (thành công, sai mật khẩu, không tìm thấy user...).
- Các thông báo server chủ động gửi cho client (có tin nhắn mới, bạn bè online,
  lời mời kết bạn, lời mời vào nhóm, đối phương ngắt kết nối...).
- Một ví dụ về phiên làm việc đầy đủ.

---

## 9. Ghi log hoạt động

Server ghi lại các hoạt động quan trọng vào file trong thư mục `logs/` (ví dụ
`logs/server.log`), mỗi sự kiện một dòng, có kèm thời gian. Ví dụ các sự kiện cần ghi:

- Có client kết nối hoặc ngắt kết nối.
- Đăng ký, đăng nhập thành công hoặc thất bại.
- Kết bạn, hủy kết bạn.
- Gửi tin nhắn, tạo nhóm, vào nhóm, rời nhóm.

Ví dụ một dòng log (định dạng cụ thể do nhóm quyết định):

```
2026-11-15 20:30:12 | LOGIN | user=an | OK
```

---
