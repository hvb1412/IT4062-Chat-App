/* TUẦN 1 — A5: Xử lý tín hiệu và lỗi I/O.
 * Đây là phiên bản code để đọc hiểu, chạy thử và tích hợp; chưa phải commit Git.
 * Chép nội dung vào server.c trong repo làm bài rồi review/test trước khi commit.
 * Nguồn tham khảo socket/select: https://github.com/mxngocqb/IT4062
 */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

/* 1. Thư viện chuẩn C và thư viện hệ thống POSIX. */
#include <arpa/inet.h>
#include <errno.h>
#include <signal.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

/* 2. Hằng số và giới hạn của chương trình. */
#define MAX_CLIENTS 64

/* 4. Khai báo hàm để các phần bên dưới có thể gọi lẫn nhau. */
int parse_port(const char *text, unsigned short *port);
int send_all(int fd, const char *data, size_t length);
static void stop_server(int signo);
int main(int argc, char **argv);

/* 5. Biến dùng chung của chương trình. */
/* Mẫu select server tham khảo mxngocqb/IT4062; bản này sửa cách thu hồi ô client.
 * Tuần 1 chỉ echo byte, chưa có lệnh ứng dụng, tài khoản hoặc giao thức chat. */

static volatile sig_atomic_t stopping;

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

static void stop_server(int signo)
{
    (void)signo;
    stopping = 1;
}

/* 7. Điểm bắt đầu chương trình. */
int main(int argc, char **argv)
{
    unsigned short port;
    if (argc != 3 || parse_port(argv[2], &port) < 0) {
        fprintf(stderr, "Usage: %s <bind-ipv4> <port>\n", argv[0]);
        return EXIT_FAILURE;
    }
    struct sockaddr_in address = {0};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    if (inet_pton(AF_INET, argv[1], &address.sin_addr) != 1)
        return EXIT_FAILURE;
    struct sigaction action = {0};
    action.sa_handler = stop_server;
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGINT, &action, NULL) < 0 || sigaction(SIGTERM, &action, NULL) < 0)
        return EXIT_FAILURE;
    int listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listener < 0) {
        perror("socket");
        return EXIT_FAILURE;
    }
    int reuse = 1;
    if (listener >= FD_SETSIZE ||
        setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) < 0 ||
        bind(listener, (struct sockaddr *)&address, sizeof(address)) < 0 || listen(listener, 16) < 0) {
        perror("listener");
        close(listener);
        return EXIT_FAILURE;
    }
    int clients[MAX_CLIENTS];
    for (int i = 0; i < MAX_CLIENTS; ++i)
        clients[i] = -1;
    int status = EXIT_SUCCESS;
    fprintf(stderr, "TCP echo ready: %s:%u\n", argv[1], (unsigned)port);
    while (!stopping) {
        /* select() sửa tập fd nên phải dựng lại trước mỗi lần chờ. */
        fd_set reads;
        FD_ZERO(&reads);
        FD_SET(listener, &reads);
        int maxfd = listener;
        for (int i = 0; i < MAX_CLIENTS; ++i)
            if (clients[i] >= 0) {
                FD_SET(clients[i], &reads);
                if (clients[i] > maxfd)
                    maxfd = clients[i];
            }
        struct timeval timeout = {1, 0};
        if (select(maxfd + 1, &reads, NULL, NULL, &timeout) < 0) {
            if (errno == EINTR)
                continue;
            perror("select");
            status = EXIT_FAILURE;
            break;
        }
        for (int i = 0; i < MAX_CLIENTS; ++i) {
            if (clients[i] < 0 || !FD_ISSET(clients[i], &reads))
                continue;
            char buffer[1024];
            ssize_t count = recv(clients[i], buffer, sizeof(buffer), 0);
            if (count < 0 && errno == EINTR)
                continue;
            if (count <= 0 || send_all(clients[i], buffer, (size_t)count) < 0) {
                close(clients[i]);
                clients[i] = -1;
            }
        }
        /* Chỉ thêm fd mới sau khi đã xử lý hết kết quả select() cũ. */
        if (!stopping && FD_ISSET(listener, &reads)) {
            int fd = accept(listener, NULL, NULL);
            if (fd < 0)
                continue;
            int slot = -1;
            for (int i = 0; i < MAX_CLIENTS; ++i)
                if (clients[i] < 0) {
                    slot = i;
                    break;
                }
            if (slot < 0 || fd >= FD_SETSIZE)
                close(fd);
            else
                clients[slot] = fd;
        }
    }
    for (int i = 0; i < MAX_CLIENTS; ++i)
        if (clients[i] >= 0)
            close(clients[i]);
    close(listener);
    return status;
}
