# Kết quả kiểm thử tải

Thời điểm: 2026-11-14T23:16:02.657354+07:00

| Kịch bản | Thành công | Lỗi | Thông lượng/s | p95 ms | p99 ms | Đạt |
|---|---:|---:|---:|---:|---:|---|
| PING/1 clients | 109056 | 0 | 21810.58 | 0.079 | 0.171 | True |
| PING/8 clients | 180411 | 0 | 36080.54 | 0.262 | 0.396 | True |
| PING/16 clients | 222378 | 0 | 44472.75 | 0.486 | 0.637 | True |
| PING/32 clients | 406999 | 0 | 81391.04 | 0.487 | 0.638 | True |
| PING/64 clients | 464363 | 0 | 92854.48 | 0.785 | 0.999 | True |
| SLOW/one incomplete frame + 8 active clients | 188996 | 0 | 37797.67 | 0.276 | 0.482 | True |
| CHAT/16 pairs | 175323 | 0 | 35059.05 | 0.632 | 0.686 | True |
| CAPACITY/64+1 | — | — | — | — | — | True |

RSS cực đại: 3416 KiB. CPU server: 16.92 giây.

Kết quả trên localhost WSL, không suy ra năng lực production hoặc hiệu năng qua LAN/Internet.
