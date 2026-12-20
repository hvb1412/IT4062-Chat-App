/* TUẦN 1 — B4: Dùng select cho bàn phím và mạng.
 * Đây là phiên bản code để đọc hiểu, chạy thử và tích hợp; chưa phải commit Git.
 * Chép nội dung vào client.c trong repo làm bài rồi review/test trước khi commit.
 * Nguồn tham khảo socket/select: https://github.com/mxngocqb/IT4062
 */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

/* 1. Thư viện chuẩn C và thư viện hệ thống POSIX. */
#include <arpa/inet.h>
#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

/* 4. Khai báo hàm để các phần bên dưới có thể gọi lẫn nhau. */
int parse_port(const char *text, unsigned short *port);
int send_all(int fd, const char *data, size_t length);
static int open_connection(int argc, char **argv);
int main(int argc, char **argv);

/* 6. Cài đặt các hàm xử lý. */
/* Chỉ chấp nhận cổng có chữ số và nằm trong khoảng 1–65535. */
int parse_port(const char *text, unsigned short *port)
{
    if (!*text)
        return -1;
    for (const char *p = text; *p; ++p)
        if (*p < '0' || *p > '9')
            return -1;
    errno = 0;
    char *end;
    unsigned long value = strtoul(text, &end, 10);
    if (errno || *end || !value || value > 65535)
        return -1;
    *port = (unsigned short)value;
    return 0;
}

/* Bài nền tảng dùng socket chặn: lặp lại khi send() gửi chưa hết.
 * Chỉ dùng dữ liệu ngắn khi demo; tuần 2 thay bằng hàng đợi không chặn. */
int send_all(int fd, const char *data, size_t length)
{
    size_t sent = 0;
    while (sent < length) {
        ssize_t n = send(fd, data + sent, length - sent, MSG_NOSIGNAL);
        if (n > 0)
            sent += (size_t)n;
        else if (n < 0 && errno == EINTR)
            continue;
        else
            return -1;
    }
    return 0;
}

/* Bài thực hành theo từng bước; chỉ dùng kiến thức socket/select Chương 3. */

/* Kết nối bằng IPv4/cổng được truyền từ dòng lệnh. */
static int open_connection(int argc, char **argv)
{
    unsigned short port;
    if (argc != 3 || parse_port(argv[2], &port) < 0) {
        fprintf(stderr, "Usage: %s <server-ipv4> <port>\n", argv[0]);
        return -1;
    }
    struct sockaddr_in address = {0};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    if (inet_pton(AF_INET, argv[1], &address.sin_addr) != 1)
        return -1;
    int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd < 0) return -1;
    if (connect(fd, (struct sockaddr *)&address, sizeof(address)) < 0) {
        perror("connect");
        close(fd);
        return -1;
    }
    return fd;
}

/* 7. Điểm bắt đầu chương trình. */
/* Bước B4: trao đổi tương tác bằng select thay cho gửi xong rồi mới nhận.
 * B5 bổ sung phân biệt lỗi/EOF, thử lại khi EINTR và trạng thái thoát chính xác. */
int main(int argc, char **argv)
{
    int fd = open_connection(argc, argv);
    if (fd < 0 || fd >= FD_SETSIZE) {
        if (fd >= 0) close(fd);
        return EXIT_FAILURE;
    }
    int input_done = 0;
    while (1) {
        fd_set reads;
        FD_ZERO(&reads);
        FD_SET(fd, &reads);
        if (!input_done) FD_SET(STDIN_FILENO, &reads);
        if (select(fd + 1, &reads, NULL, NULL, NULL) < 0) break;
        if (FD_ISSET(fd, &reads)) {
            char buffer[1024];
            ssize_t count = recv(fd, buffer, sizeof(buffer), 0);
            if (count <= 0) break;
            fwrite(buffer, 1, (size_t)count, stdout);
            fflush(stdout);
        }
        if (!input_done && FD_ISSET(STDIN_FILENO, &reads)) {
            char buffer[1024];
            ssize_t count = read(STDIN_FILENO, buffer, sizeof(buffer));
            if (count <= 0) {
                input_done = 1;
                if (shutdown(fd, SHUT_WR) < 0) break;
            } else if (send_all(fd, buffer, (size_t)count) < 0) break;
        }
    }
    close(fd);
    return EXIT_SUCCESS;
}
