/* Tham khảo select_server.c và pthread_chatroom.c trong mxngocqb/IT4062.
 * Xem docs/NGUON_THAM_KHAO.md để biết phiên bản nguồn và các phần đã điều chỉnh. */
#include "net.h"
#include "stream.h"

#include <arpa/inet.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

#define MAX_CLIENTS 64

struct client {
    int fd;
    int closing;
    char nickname[25];
    struct line_reader input;
    struct out_queue output;
};

/* Dùng vùng nhớ tĩnh để tránh mảng lớn trên ngăn xếp; một vòng lặp quản lý toàn bộ trạng thái. */
static struct client clients[MAX_CLIENTS];
static volatile sig_atomic_t stopping;

/* Hàm xử lý tín hiệu chỉ đặt cờ; vòng lặp chính sẽ đóng socket và dọn tài nguyên. */
static void stop_server(int signo)
{
    (void)signo;
    stopping = 1;
}

/* Thông báo trạng thái nếu có phiên đăng nhập, đóng socket và trả ô về trạng thái trống. */
static void remove_client(struct client *client)
{
    fprintf(stderr, "Disconnected fd=%d\n", client->fd);
    close(client->fd);
    memset(client, 0, sizeof(*client));
    client->fd = -1;
}

/* Tìm người đã JOIN; tên là định danh tạm của kết nối, chưa phải tài khoản. */
static struct client *find_name(const char *name)
{
    for (int i = 0; i < MAX_CLIENTS; ++i)
        if (clients[i].fd >= 0 && !clients[i].closing && strcmp(clients[i].nickname, name) == 0)
            return &clients[i];
    return NULL;
}

static int handle_line(const char *line, void *context)
{
    struct client *client = context;
    if (strcmp(line, "PING") == 0)
        return queue_line(&client->output, "100 PONG");
    if (strcmp(line, "QUIT") == 0) {
        queue_line(&client->output, "100 BYE");
        client->closing = 1;
        return 1;
    }
    if (strncmp(line, "JOIN ", 5) == 0) {
        const char *name = line + 5;
        size_t length = strlen(name);
        if (length < 3 || length > 24)
            return queue_line(&client->output, "400 INVALID NICKNAME");
        for (const char *p = name; *p; ++p)
            if (!((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '_'))
                return queue_line(&client->output, "400 INVALID NICKNAME");
        if (client->nickname[0] || find_name(name))
            return queue_line(&client->output, "409 NAME IN USE");
        strcpy(client->nickname, name);
        return queue_line(&client->output, "100 JOINED");
    }
    if (!*line)
        return queue_line(&client->output, "400 UNKNOWN COMMAND");
    if (!client->nickname[0])
        return queue_line(&client->output, "401 JOIN REQUIRED");
    if (strcmp(line, "WHO") == 0) {
        char response[64];
        for (int i = 0; i < MAX_CLIENTS; ++i)
            if (clients[i].fd >= 0 && !clients[i].closing && clients[i].nickname[0]) {
                snprintf(response, sizeof(response), "ITEM USER %s", clients[i].nickname);
                if (queue_line(&client->output, response) < 0)
                    return -1;
            }
        return queue_line(&client->output, "100 END");
    }
    if (strncmp(line, "PMSG ", 5) == 0) {
        char copy[LINE_MAX_BYTES + 1];
        strcpy(copy, line + 5);
        char *body = strchr(copy, ' ');
        if (!body)
            return queue_line(&client->output, "400 SYNTAX");
        *body++ = '\0';
        if (!*body || strlen(body) > 1000)
            return queue_line(&client->output, "400 MESSAGE LENGTH");
        struct client *recipient = find_name(copy);
        if (!recipient)
            return queue_line(&client->output, "404 NO USER");
        char response[1100];
        snprintf(response, sizeof(response), "EVENT PMSG %s %s", client->nickname, body);
        if (queue_line(&recipient->output, response) < 0)
            return queue_line(&client->output, "503 RECIPIENT TOO SLOW");
        return queue_line(&client->output, "100 SENT");
    }
    return queue_line(&client->output, "400 UNKNOWN COMMAND");
}

/* Cách thêm/xóa client tham khảo pthread_chatroom.c của mxngocqb/IT4062.
 * Bản này dùng mảng cố định và một vòng select(), không dùng đa luồng
 * hay danh sách liên kết chia sẻ. Ô client đã ngắt được dùng lại cho kết nối mới. */
static struct client *add_client(int fd)
{
    for (size_t i = 0; i < MAX_CLIENTS; ++i) {
        if (clients[i].fd == -1) {
            memset(&clients[i], 0, sizeof(clients[i]));
            clients[i].fd = fd;
            return &clients[i];
        }
    }
    return NULL;
}

/* Nhận một kết nối đang chờ, kiểm tra giới hạn fd rồi đưa client vào mảng quản lý. */
static void accept_client(int listener)
{
    struct sockaddr_in peer;
    socklen_t size = sizeof(peer);
    int fd = accept(listener, (struct sockaddr *)&peer, &size);
    if (fd < 0) {
        if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)
            perror("accept");
        return;
    }
    if (fd >= FD_SETSIZE || set_nonblocking(fd) < 0) {
        close(fd);
        return;
    }
    if (add_client(fd) != NULL) {
        char ip[INET_ADDRSTRLEN];
        if (inet_ntop(AF_INET, &peer.sin_addr, ip, sizeof(ip)) == NULL)
            strcpy(ip, "unknown");
        fprintf(stderr, "Connected %s:%u fd=%d\n", ip,
                (unsigned)ntohs(peer.sin_port), fd);
        return;
    }
    fprintf(stderr, "Connection rejected: capacity reached\n");
    close(fd);
}

int main(int argc, char **argv)
{
    unsigned short port;
    if (argc != 3 || parse_port(argv[2], &port) < 0) {
        fprintf(stderr, "Usage: %s <bind-ipv4> <port 1..65535>\n", argv[0]);
        return EXIT_FAILURE;
    }
    struct sockaddr_in address = {0};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    if (inet_pton(AF_INET, argv[1], &address.sin_addr) != 1) {
        fprintf(stderr, "Invalid IPv4 address\n");
        return EXIT_FAILURE;
    }
    struct sigaction action = {0};
    action.sa_handler = stop_server;
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGINT, &action, NULL) < 0 ||
        sigaction(SIGTERM, &action, NULL) < 0) {
        perror("sigaction");
        return EXIT_FAILURE;
    }
    int listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listener < 0) {
        perror("socket");
        return EXIT_FAILURE;
    }
    int reuse = 1;
    if (listener >= FD_SETSIZE ||
        setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) < 0 ||
        set_nonblocking(listener) < 0 ||
        bind(listener, (struct sockaddr *)&address, sizeof(address)) < 0 ||
        listen(listener, 16) < 0) {
        fprintf(stderr, "Listener setup failed (fd must be < FD_SETSIZE)\n");
        perror("listener");
        close(listener);
        return EXIT_FAILURE;
    }
    for (size_t i = 0; i < MAX_CLIENTS; ++i)
        clients[i].fd = -1;
    fprintf(stderr, "Listening on %s:%u (select, max %d clients)\n",
            argv[1], (unsigned)port, MAX_CLIENTS);
    int status = EXIT_SUCCESS;
    while (!stopping) {
        fd_set reads, writes;
        FD_ZERO(&reads);
        FD_ZERO(&writes);
        FD_SET(listener, &reads);
        int maxfd = listener;
        for (size_t i = 0; i < MAX_CLIENTS; ++i) {
            struct client *client = &clients[i];
            if (client->fd < 0)
                continue;
            if (!client->closing)
                FD_SET(client->fd, &reads);
            if (client->output.used)
                FD_SET(client->fd, &writes);
            if (client->fd > maxfd)
                maxfd = client->fd;
        }
        /* Tạo lại tập mô tả và thời gian chờ vì select() thay đổi các giá trị này.
         * Thời gian chờ hữu hạn giúp nhận cờ dừng kể cả khi tín hiệu đến ngay trước select(). */
        struct timeval timeout = {1, 0};
        if (select(maxfd + 1, &reads, &writes, NULL, &timeout) < 0) {
            if (errno == EINTR)
                continue;
            perror("select");
            status = EXIT_FAILURE;
            break;
        }
        for (size_t i = 0; i < MAX_CLIENTS; ++i) {
            struct client *client = &clients[i];
            if (client->fd < 0)
                continue;
            if (FD_ISSET(client->fd, &reads)) {
                char buffer[2048];
                ssize_t count = recv(client->fd, buffer, sizeof(buffer), 0);
                if (count > 0) {
                    if (line_feed(&client->input, buffer, (size_t)count,
                                  handle_line, client) < 0) {
                        /* Thông điệp sai định dạng hoặc hàng đợi gửi đầy: đóng riêng kết nối này. */
                        remove_client(client);
                        continue;
                    }
                } else if (count == 0) {
                    if (client->input.used != 0) {
                        remove_client(client); /* Đối phương đóng chiều gửi khi thông điệp còn dang dở. */
                        continue;
                    }
                    client->closing = 1; /* Gửi hết phản hồi đang chờ sau khi đối phương đóng chiều gửi. */
                } else if (errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK) {
                    remove_client(client);
                    continue;
                }
            }
            if (FD_ISSET(client->fd, &writes) &&
                flush_queue(client->fd, &client->output) < 0) {
                remove_client(client);
                continue;
            }
            if (client->closing && client->output.used == 0)
                remove_client(client);
        }
        /* Nhận kết nối mới sau khi xử lý tập fd cũ, tránh nhầm khi số fd được tái sử dụng. */
        if (!stopping && FD_ISSET(listener, &reads))
            accept_client(listener);
    }
    for (size_t i = 0; i < MAX_CLIENTS; ++i)
        if (clients[i].fd >= 0)
            remove_client(&clients[i]);
    close(listener);
    return status;
}
