/* Theo dõi stdin và socket như select_client.c của mxngocqb/IT4062.
 * Nhập nội dung bất kỳ; server trả lại đúng byte đã nhận, không diễn giải lệnh. */
#include "net.h"
#include <arpa/inet.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    unsigned short port;
    if (argc != 3 || parse_port(argv[2], &port) < 0) {
        fprintf(stderr, "Usage: %s <server-ipv4> <port>\n", argv[0]);
        return EXIT_FAILURE;
    }
    struct sockaddr_in server = {0};
    server.sin_family = AF_INET;
    server.sin_port = htons(port);
    if (inet_pton(AF_INET, argv[1], &server.sin_addr) != 1)
        return EXIT_FAILURE;
    int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd < 0)
        return EXIT_FAILURE;
    if (fd >= FD_SETSIZE || connect(fd, (struct sockaddr *)&server, sizeof(server)) < 0) {
        perror("connect");
        close(fd);
        return EXIT_FAILURE;
    }
    int input_done = 0, status = EXIT_SUCCESS;
    while (1) {
        fd_set reads;
        FD_ZERO(&reads);
        FD_SET(fd, &reads);
        if (!input_done)
            FD_SET(STDIN_FILENO, &reads);
        if (select(fd + 1, &reads, NULL, NULL, NULL) < 0) {
            if (errno == EINTR)
                continue;
            status = EXIT_FAILURE;
            break;
        }
        if (FD_ISSET(fd, &reads)) {
            char buffer[1024];
            ssize_t count = recv(fd, buffer, sizeof(buffer), 0);
            if (count < 0 && errno == EINTR)
                continue;
            if (count <= 0) {
                if (count < 0)
                    status = EXIT_FAILURE;
                break;
            }
            /* In theo số byte thực nhận, không giả định recv() thêm ký tự NUL. */
            fwrite(buffer, 1, (size_t)count, stdout);
            fflush(stdout);
        }
        if (!input_done && FD_ISSET(STDIN_FILENO, &reads)) {
            char buffer[1024];
            ssize_t count = read(STDIN_FILENO, buffer, sizeof(buffer));
            if (count < 0) {
                if (errno == EINTR)
                    continue;
                status = EXIT_FAILURE;
                break;
            }
            if (!count) {
                /* Ctrl+D: dừng gửi nhưng vẫn nhận nốt dữ liệu echo đang chờ. */
                input_done = 1;
                if (shutdown(fd, SHUT_WR) < 0) {
                    status = EXIT_FAILURE;
                    break;
                }
            } else if (send_all(fd, buffer, (size_t)count) < 0) {
                status = EXIT_FAILURE;
                break;
            }
        }
    }
    close(fd);
    return status;
}
