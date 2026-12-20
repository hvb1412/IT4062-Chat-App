/* Theo dõi bàn phím và socket bằng select(), tham khảo ví dụ giảng dạy tại
 * mxngocqb/IT4062: 4-Chap4/L5-IOMultiPlexing/select_client.c.
 * Bổ sung tách thông điệp, hàng đợi gửi và xử lý kết thúc luồng (EOF). */
#include "net.h"
#include "stream.h"

#include <arpa/inet.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

struct client_state {
    struct out_queue output;
    int input_done;
};

/* Xử lý một dòng hoàn chỉnh từ server và in ngay ra terminal. */
static int print_line(const char *line, void *context)
{
    (void)context;
    puts(line);
    fflush(stdout);
    return 0;
}

/* Xử lý lệnh cục bộ hoặc đổi lệnh nhập thành thông điệp gửi server. */
static int submit_input(char *line, struct client_state *state)
{
    if (strcmp(line, "/help") == 0) {
        puts("Commands: /register NAME PASSWORD, /login NAME PASSWORD, /logout,");
        puts("/passwd OLD NEW, /add NAME, /requests, /accept NAME, /reject NAME,");
        puts("/friends, /unfriend NAME, /ping, /quit");
        puts("/msg NAME TEXT, /endchat NAME");
        return 0;
    }
    if (line[0] == '/' && strcmp(line, "/quit") && strcmp(line, "/ping")) {
        memmove(line, line + 1, strlen(line));
        for (char *p = line; *p && *p != ' '; ++p)
            if (*p >= 'a' && *p <= 'z')
                *p = (char)(*p - 'a' + 'A');
    }
    if (strcmp(line, "/quit") == 0)
        strcpy(line, "QUIT");
    else if (strcmp(line, "/ping") == 0)
        strcpy(line, "PING");
    if (*line == '\0')
        return 0;
    if (queue_line(&state->output, line) < 0) {
        fprintf(stderr, "Input/output buffer limit reached\n");
        return -1;
    }
    if (strcmp(line, "QUIT") == 0)
        state->input_done = 1;
    return 0;
}

int main(int argc, char **argv)
{
    unsigned short port;
    if (argc != 3 || parse_port(argv[2], &port) < 0) {
        fprintf(stderr, "Usage: %s <server-ipv4> <port 1..65535>\n", argv[0]);
        return EXIT_FAILURE;
    }
    struct sockaddr_in server = {0};
    server.sin_family = AF_INET;
    server.sin_port = htons(port);
    if (inet_pton(AF_INET, argv[1], &server.sin_addr) != 1) {
        fprintf(stderr, "Invalid IPv4 address\n");
        return EXIT_FAILURE;
    }
    int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd < 0) {
        perror("socket");
        return EXIT_FAILURE;
    }
    /* Ở phiên bản này, lần kết nối ban đầu dùng chế độ chặn; tuần 5 bổ sung giới hạn chờ. */
    if (fd >= FD_SETSIZE || connect(fd, (struct sockaddr *)&server, sizeof(server)) < 0 ||
        set_nonblocking(fd) < 0) {
        perror("connect/setup");
        close(fd);
        return EXIT_FAILURE;
    }
    fprintf(stderr, "Connected. Type /help for commands (or raw protocol lines)\n");
    struct client_state state = {0};
    struct line_reader incoming = {0};
    char input[LINE_MAX_BYTES + 1];
    size_t input_used = 0;
    int write_closed = 0;
    int status = EXIT_SUCCESS;
    while (1) {
        fd_set reads, writes;
        FD_ZERO(&reads);
        FD_ZERO(&writes);
        FD_SET(fd, &reads);
        if (!state.input_done)
            FD_SET(STDIN_FILENO, &reads);
        if (state.output.used)
            FD_SET(fd, &writes);
        if (select(fd + 1, &reads, &writes, NULL, NULL) < 0) {
            if (errno == EINTR)
                continue;
            perror("select");
            status = EXIT_FAILURE;
            break;
        }
        if (FD_ISSET(fd, &reads)) {
            char buffer[2048];
            ssize_t count = recv(fd, buffer, sizeof(buffer), 0);
            if (count > 0) {
                if (line_feed(&incoming, buffer, (size_t)count, print_line, NULL) < 0) {
                    fprintf(stderr, "Invalid server frame\n");
                    status = EXIT_FAILURE;
                    break;
                }
            } else if (count == 0) {
                fprintf(stderr, "Server closed connection\n");
                if (incoming.used || state.output.used || !state.input_done)
                    status = EXIT_FAILURE;
                break;
            } else if (errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK) {
                perror("recv");
                status = EXIT_FAILURE;
                break;
            }
        }
        /* Dùng read() để tránh bộ đệm riêng của fgets() giữ dữ liệu mà select() không nhìn thấy. */
        if (!state.input_done && FD_ISSET(STDIN_FILENO, &reads)) {
            char buffer[1024];
            ssize_t count = read(STDIN_FILENO, buffer, sizeof(buffer));
            if (count < 0 && errno != EINTR) {
                perror("stdin");
                status = EXIT_FAILURE;
                break;
            }
            if (count == 0) {
                if (input_used) {
                    input[input_used] = '\0';
                    if (submit_input(input, &state) < 0) {
                        status = EXIT_FAILURE;
                        break;
                    }
                }
                state.input_done = 1;
            }
            for (ssize_t i = 0; i < count && !state.input_done; ++i) {
                if (buffer[i] == '\n') {
                    if (input_used && input[input_used - 1] == '\r')
                        --input_used;
                    input[input_used] = '\0';
                    if (submit_input(input, &state) < 0) {
                        status = EXIT_FAILURE;
                        break;
                    }
                    input_used = 0;
                } else if (buffer[i] == '\0' || input_used >= LINE_MAX_BYTES) {
                    fprintf(stderr, "Invalid or oversized input\n");
                    status = EXIT_FAILURE;
                    break;
                } else {
                    input[input_used++] = buffer[i];
                }
            }
            if (status != EXIT_SUCCESS)
                break;
        }
        if (FD_ISSET(fd, &writes) && flush_queue(fd, &state.output) < 0) {
            perror("send");
            status = EXIT_FAILURE;
            break;
        }
        if (state.input_done && state.output.used == 0 && !write_closed) {
            if (shutdown(fd, SHUT_WR) < 0) {
                perror("shutdown");
                status = EXIT_FAILURE;
                break;
            }
            write_closed = 1;
        }
    }
    close(fd);
    return status;
}
