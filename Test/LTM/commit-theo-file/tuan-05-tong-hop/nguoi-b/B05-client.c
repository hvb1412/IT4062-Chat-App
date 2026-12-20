/* TUẦN 5 — B5: Cho phép cấu hình connect timeout 1..30 giây ở dòng lệnh.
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
#include <fcntl.h>
#include <signal.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

/* 2. Hằng số và giới hạn của chương trình. */
#define LINE_MAX_BYTES 4096
#define OUT_CAPACITY 16384

/* 3. Các kiểu dữ liệu dùng chung. */
/* Mỗi thông điệp có tối đa 4096 byte nội dung, kết thúc bằng CRLF (\r\n). */

struct line_reader {
    char data[LINE_MAX_BYTES + 2];
    size_t used;
};

struct out_queue {
    char data[OUT_CAPACITY];
    size_t used;
};

/* Hàm xử lý dòng trả 0 để tiếp tục, 1 để dừng, -1 khi có lỗi.
 * Dòng có ký tự kết thúc NUL và chỉ được sử dụng trong lúc hàm đang chạy. */
typedef int (*line_callback)(const char *line, void *context);

struct client_state {
    struct out_queue output;
    int input_done;
    char username[25];
};

/* 4. Khai báo hàm để các phần bên dưới có thể gọi lẫn nhau. */
int line_feed(struct line_reader *reader, const char *data, size_t length, line_callback callback,
    void *context);
int queue_line(struct out_queue *queue, const char *line);
int parse_port(const char *text, unsigned short *port);
int set_nonblocking(int fd);
int flush_queue(int fd, struct out_queue *queue);
static void stop_client(int signo);
static int connect_with_timeout(int fd, const struct sockaddr_in *server);
static int print_line(const char *line, void *context);
static int valid_local_command(const char *line);
static int submit_input(char *line, struct client_state *state);
int main(int argc, char **argv);

/* 5. Biến dùng chung của chương trình. */
static int connect_timeout_seconds = 5;

/* Theo dõi bàn phím và socket bằng select(), tham khảo ví dụ giảng dạy tại
 * mxngocqb/IT4062: 4-Chap4/L5-IOMultiPlexing/select_client.c.
 * Bổ sung tách thông điệp, hàng đợi gửi và xử lý kết thúc luồng (EOF). */

static volatile sig_atomic_t stopping;

/* 6. Cài đặt các hàm xử lý. */
/* Ghép từng byte nhận được thành dòng hoàn chỉnh; giữ lại phần chưa đủ CRLF. */
int line_feed(struct line_reader *reader, const char *data, size_t length,
              line_callback callback, void *context)
{
    for (size_t i = 0; i < length; ++i) {
        unsigned char byte = (unsigned char)data[i];
        /* Từ chối byte NUL và ký tự CR không được theo ngay sau bởi LF. */
        if (byte == 0 || (reader->used > 0 &&
            reader->data[reader->used - 1] == '\r' && byte != '\n'))
            return -1;
        if (byte == '\n') {
            if (reader->used == 0 || reader->data[reader->used - 1] != '\r')
                return -1;
            reader->data[reader->used - 1] = '\0';
            reader->used = 0;
            int result = callback(reader->data, context);
            if (result != 0)
                return result;
        } else {
            if (reader->used >= LINE_MAX_BYTES + 1 ||
                (byte != '\r' && reader->used >= LINE_MAX_BYTES))
                return -1;
            reader->data[reader->used++] = (char)byte;
        }
    }
    return 0;
}

/* Kiểm tra giới hạn, nối CRLF rồi thêm thông điệp vào hàng đợi gửi. */
int queue_line(struct out_queue *queue, const char *line)
{
    size_t length = strlen(line);
    if (length > LINE_MAX_BYTES || strpbrk(line, "\r\n") != NULL ||
        length + 2 > OUT_CAPACITY - queue->used)
        return -1;
    memcpy(queue->data + queue->used, line, length);
    memcpy(queue->data + queue->used + length, "\r\n", 2);
    queue->used += length + 2;
    return 0;
}

/* Chuyển chuỗi thành cổng 1–65535, từ chối ký tự lạ và giá trị tràn. */
int parse_port(const char *text, unsigned short *port)
{
    if (*text == '\0')
        return -1;
    for (const char *p = text; *p; ++p)
        if (*p < '0' || *p > '9')
            return -1;
    errno = 0;
    char *end;
    unsigned long value = strtoul(text, &end, 10);
    if (errno || *end || value == 0 || value > 65535)
        return -1;
    *port = (unsigned short)value;
    return 0;
}

/* Giữ các cờ hiện tại và thêm O_NONBLOCK để socket không chờ dữ liệu vô hạn. */
int set_nonblocking(int fd)
{
    int flags = fcntl(fd, F_GETFL, 0);
    return flags < 0 ? -1 : fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

/* Lặp gửi dữ liệu; khi gửi thiếu thì dồn phần chưa gửi về đầu hàng đợi. */
int flush_queue(int fd, struct out_queue *queue)
{
    while (queue->used > 0) {
        ssize_t sent = send(fd, queue->data, queue->used, MSG_NOSIGNAL);
        if (sent > 0) {
            queue->used -= (size_t)sent;
            /* Chỉ loại phần đã gửi thành công, giữ nguyên thứ tự các byte còn lại. */
            memmove(queue->data, queue->data + sent, queue->used);
        } else if (sent < 0 && errno == EINTR) {
            /* Tín hiệu ngắt lời gọi hệ thống: thử gửi lại. */
            continue;
        } else if (sent < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            return 0;
        } else {
            return -1;
        }
    }
    return 0;
}

/* Đặt cờ dừng để vòng lặp chính gửi QUIT và thoát có kiểm soát. */
static void stop_client(int signo)
{
    (void)signo;
    stopping = 1;
}

/* Kết nối POSIX không chặn: sau khi select() báo sẵn sàng phải kiểm tra SO_ERROR. */
static int connect_with_timeout(int fd, const struct sockaddr_in *server)
{
    if (set_nonblocking(fd) < 0)
        return -1;
    if (connect(fd, (const struct sockaddr *)server, sizeof(*server)) == 0)
        return 0;
    if (errno != EINPROGRESS)
        return -1;
    fd_set writes;
    FD_ZERO(&writes);
    FD_SET(fd, &writes);
    struct timeval timeout = {connect_timeout_seconds, 0};
    int ready = select(fd + 1, NULL, &writes, NULL, &timeout);
    if (ready <= 0) {
        if (ready == 0)
            errno = ETIMEDOUT;
        return -1;
    }
    int error;
    socklen_t size = sizeof(error);
    if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &size) < 0)
        return -1;
    if (error) {
        errno = error;
        return -1;
    }
    return 0;
}

/* Xử lý một dòng hoàn chỉnh từ server và in ngay ra terminal. */
static int print_line(const char *line, void *context)
{
    struct client_state *state = context;
    if (!strncmp(line, "100 LOGGED IN ", 14))
        snprintf(state->username, sizeof(state->username), "%.24s", line + 14);
    else if (!strcmp(line, "100 LOGGED OUT"))
        state->username[0] = '\0';
    if (!strncmp(line, "100 LOGGED IN ", 14) && !state->input_done)
        if (queue_line(&state->output, "FRIENDS") < 0) return -1;
    if (!strncmp(line, "EVENT ", 6)) printf("[Thong bao] %s\n", line);
    else puts(line);
    fflush(stdout);
    return 0;
}

/* Xử lý lệnh cục bộ hoặc đổi lệnh nhập thành thông điệp gửi server. */
static int valid_local_command(const char *line)
{
    char copy[LINE_MAX_BYTES + 1];
    strcpy(copy, line);
    char *save;
    char *command = strtok_r(copy, " ", &save);
    if (!command) return 1;
    char *first = strtok_r(NULL, " ", &save);
    char *second = strtok_r(NULL, " ", &save);
    if (!strcmp(command, "REGISTER") || !strcmp(command, "LOGIN") || !strcmp(command, "PASSWD"))
        return first && second && !strtok_r(NULL, " ", &save) &&
               strlen(first) <= 128 && strlen(second) >= 8 && strlen(second) <= 128;
    if (!strcmp(command, "ADD") || !strcmp(command, "ACCEPT") ||
        !strcmp(command, "REJECT") || !strcmp(command, "UNFRIEND") || !strcmp(command, "ENDCHAT"))
        return first && strlen(first) >= 3 && strlen(first) <= 24 && !second;
    if (!strcmp(command, "MSG")) {
        const char *name = strchr(line, ' ');
        const char *body = name ? strchr(name + 1, ' ') : NULL;
        return first && body && body[1] && strlen(body + 1) <= 1000;
    }
    return 1;
}

static int submit_input(char *line, struct client_state *state)
{
    if (!strcmp(line, "/status")) {
        printf("Session: %s\n", state->username[0] ? state->username : "not logged in");
        return 0;
    }
    if (strcmp(line, "/help") == 0) {
        puts("/register NAME PASS, /login NAME PASS, /logout, /passwd OLD NEW");
        puts("/add NAME, /requests, /accept NAME, /reject NAME, /unfriend NAME, /friends");
        puts("/msg NAME TEXT, /endchat NAME, /ping, /quit");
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
    if (strncmp(line, "/echo ", 6) == 0) {
        memmove(line, line + 1, strlen(line));
        memcpy(line, "ECHO", 4);
    }
    if (!valid_local_command(line)) {
        fprintf(stderr, "Tham so lenh khong hop le\n");
        return 0;
    }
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

/* 7. Điểm bắt đầu chương trình. */
int main(int argc, char **argv)
{
    unsigned short port;
    if ((argc != 3 && argc != 4) || parse_port(argv[2], &port) < 0) {
        fprintf(stderr, "Usage: %s <server-ipv4> <port 1..65535>\n", argv[0]);
        return EXIT_FAILURE;
    }
    if (argc == 4) {
        unsigned short seconds;
        if (parse_port(argv[3], &seconds) < 0 || seconds > 30) {
            fprintf(stderr, "Connect timeout must be 1..30 seconds\n");
            return EXIT_FAILURE;
        }
        connect_timeout_seconds = (int)seconds;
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
    if (fd >= FD_SETSIZE || connect_with_timeout(fd, &server) < 0) {
        perror("connect/setup");
        close(fd);
        return EXIT_FAILURE;
    }
    struct sigaction action = {0};
    action.sa_handler = stop_client;
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGINT, &action, NULL) < 0 || sigaction(SIGTERM, &action, NULL) < 0) {
        perror("sigaction");
        close(fd);
        return EXIT_FAILURE;
    }
    fprintf(stderr, "Connected. Type /help for commands (or raw protocol lines)\n");
    struct client_state state = {0};
    struct line_reader incoming = {0};
    char input[LINE_MAX_BYTES + 1];
    size_t input_used = 0;
    int write_closed = 0;
    time_t shutdown_deadline = 0;
    int status = EXIT_SUCCESS;
    while (1) {
        if (write_closed) {
            struct timespec now;
            if (clock_gettime(CLOCK_MONOTONIC, &now) < 0 || now.tv_sec >= shutdown_deadline) {
                fprintf(stderr, "Shutdown timed out\n");
                status = EXIT_FAILURE;
                break;
            }
        }
        if (stopping && !state.input_done) {
            if (queue_line(&state.output, "QUIT") < 0) {
                status = EXIT_FAILURE;
                break;
            }
            state.input_done = 1;
        }
        fd_set reads, writes;
        FD_ZERO(&reads);
        FD_ZERO(&writes);
        FD_SET(fd, &reads);
        if (!state.input_done)
            FD_SET(STDIN_FILENO, &reads);
        if (state.output.used)
            FD_SET(fd, &writes);
        struct timeval timeout = {1, 0};
        if (select(fd + 1, &reads, &writes, NULL, &timeout) < 0) {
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
                if (line_feed(&incoming, buffer, (size_t)count, print_line, &state) < 0) {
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
            struct timespec now;
            if (clock_gettime(CLOCK_MONOTONIC, &now) < 0) {
                perror("clock_gettime");
                status = EXIT_FAILURE;
                break;
            }
            shutdown_deadline = now.tv_sec + 5;
        }
    }
    close(fd);
    return status;
}
