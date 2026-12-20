/* Mẫu select server tham khảo mxngocqb/IT4062; bản này sửa cách thu hồi ô client.
 * Tuần 1 chỉ echo byte, chưa có lệnh ứng dụng, tài khoản hoặc giao thức chat. */
#include "net.h"
#include <arpa/inet.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

#define MAX_CLIENTS 64
static volatile sig_atomic_t stopping;

static void stop_server(int signo)
{
    (void)signo;
    stopping = 1;
}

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
