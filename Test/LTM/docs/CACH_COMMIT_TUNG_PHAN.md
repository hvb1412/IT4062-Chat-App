# Vì sao một main.c vẫn có nhiều commit code?

File là nội dung hiện tại. Commit là một phiên bản đã ghi lại. Push gửi các commit
đã có lên remote, không tự đưa mọi thay đổi chưa commit trong máy lên GitHub.

```text
main.c ở A1: tạo listener
       ↓ sửa và commit
main.c ở A2: thêm echo
       ↓ sửa và commit
main.c ở A3: thêm vòng lặp nhiều tin
       ↓ sửa và commit
main.c ở A4: thêm select nhiều client
       ↓ sửa và commit
main.c ở A5: hoàn thiện lỗi và shutdown
```

Giảng viên có thể chọn từng commit và xem chính xác dòng code thêm/xóa so với commit trước.
Không phải năm lần push cùng một file y hệt; nếu file không đổi, git commit thông thường
sẽ báo không có thay đổi để commit.

## Điều chỉnh so với bản chuẩn bị trước

Các folder tuan-01 đến tuan-05-tong-hop đang là bản hoàn chỉnh để tham khảo.
Không dùng việc thay commit message hoặc chia ngẫu nhiên vài dòng để thay cho tiến độ chức năng.
Bảng 10 mốc trước đây chỉ chia phạm vi, chưa cung cấp các phiên bản code chạy riêng.

Đã có [mẫu tuần 1 với 5 phiên bản server và 5 phiên bản client](../commit-theo-file/tuan-01/README.md).
Dùng repo thực hành riêng và chuyển đúng một bước, chạy kiểm tra, xem diff rồi commit/push.
Theo yêu cầu mới đã bổ sung [50 file C tự chứa](../commit-theo-file/README.md) cho cả 5 tuần,
chia A/B. Bộ mới phù hợp cách chép một file về server.c/client.c rồi commit, không cần net.h hoặc module khác.

Nếu không cần mẫu có sẵn, cách làm thông thường là viết/thay đổi một chức năng ngay
trong file hiện có rồi commit sau khi hoàn thành. git add -p dùng để stage những thay đổi
độc lập bạn thực sự đã làm; nó không tự biến một file hoàn chỉnh thành năm chức năng chạy được.
