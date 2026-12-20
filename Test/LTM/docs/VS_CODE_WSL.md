# Sửa lỗi không tìm thấy net.h trong VS Code

`net.h` là header riêng của project, nằm trong `tuan-xx/include/`, không nằm cạnh
`src/server/main.c`. Makefile đã có `-Iinclude`; VS Code cũng cần biết đường dẫn đó.
Đồng thời phải chạy C/C++ extension trong WSL để tìm đúng các header Linux như sys/socket.h.

## Mở cả project trong WSL Ubuntu

1. Cài extension **WSL** của Microsoft trong VS Code trên Windows nếu chưa có.
2. Mở terminal **Ubuntu** và chạy:

```bash
cd /mnt/e/Hust/LTM
code .
```

3. Kiểm tra góc trái dưới VS Code hiện **WSL: Ubuntu**.
4. Trong Extensions, cài **C/C++** của Microsoft vào **WSL: Ubuntu** nếu được đề nghị.
5. Khi mở gốc LTM, chọn cấu hình C/C++ đúng tuần, ví dụ **WSL Ubuntu - tuan-01**,
   trong danh sách cấu hình của extension C/C++. Mỗi cấu hình chỉ dùng include/ của một tuần.
6. Nếu thông báo cũ còn tồn tại: Ctrl+Shift+P → **C/C++: Reset IntelliSense Database**.
   Có thể chạy **Developer: Reload Window** sau đó.

Cấu hình .vscode dùng đường dẫn tương đối từ workspace; không cần công cụ tạo
compile_commands.json. Khi đổi tuần trong cùng workspace, chọn lại cấu hình tương ứng
để không lấy nhầm net.h giữa các phiên bản. Mở riêng thư mục một tuần là cách đơn giản nhất.

## Nếu chỉ mở một tuần

Ví dụ `cd /mnt/e/Hust/LTM/tuan-01` rồi `code .`. Mỗi tuần có cấu hình .vscode riêng,
includePath là `${workspaceFolder}/include`, compiler `/usr/bin/gcc`.
Nhấn Ctrl+Shift+B để build bằng Makefile.

## Build đúng project

- Mở gốc LTM: Ctrl+Shift+B, chọn tuần trong danh sách.
- Mở riêng một tuần: Ctrl+Shift+B chạy make ngay trong tuần đó.
- Terminal Ubuntu: `make -C tuan-01` nếu đang ở gốc LTM; hoặc `make` nếu đang ở tuan-01.

Project có nhiều file .c; dùng Makefile để liên kết đủ các file, không chỉ biên dịch file đang mở.
Không cần sửa #include "net.h" thành đường dẫn tuyệt đối hay sao chép header sang thư mục src.
