/* TUẦN 5 — A5: Áp dụng giới hạn thử sai cả khi đổi mật khẩu.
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
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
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
#define MAX_CLIENTS 64
#define USERNAME_MAX 24
#define MESSAGE_MAX 1000
#define MAX_USERS 100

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

/* Trạng thái riêng của một kết nối, do vòng select() quản lý. */
struct client {
    int fd; /* Mô tả socket; -1 nghĩa là ô chưa dùng. */
    int closing; /* Ngừng nhận lệnh mới, gửi hết phản hồi rồi đóng. */
    int failed; /* Hàng đợi lỗi hoặc quá giới hạn: cần đóng kết nối. */
    int login_failures; /* Đếm đăng nhập sai trong kết nối hiện tại. */
    int user_id; /* 0 khi chưa xác thực. */
    char username[USERNAME_MAX + 1];
    struct line_reader input;
    struct out_queue output;
    time_t last_activity; /* Lần cuối nhận dữ liệu từ client. */
    time_t write_progress; /* Mốc tiến triển của việc gửi dữ liệu. */
};

/* Mô hình học tập: tài khoản và mật khẩu giả chỉ lưu trong RAM, không ghi ra đĩa. */
struct account {
    char name[25];
    char password[129];
};

/* 4. Khai báo hàm để các phần bên dưới có thể gọi lẫn nhau. */
int line_feed(struct line_reader *reader, const char *data, size_t length, line_callback callback,
    void *context);
int queue_line(struct out_queue *queue, const char *line);
int parse_port(const char *text, unsigned short *port);
int set_nonblocking(int fd);
int flush_queue(int fd, struct out_queue *queue);
time_t monotonic_seconds(void);
int setting_seconds(const char *name, int fallback);
int audit_init(void);
void audit_close(void);
void audit(const char *event, const struct client *client);
int reply(struct client *client, const char *format, ...);
char *next_token(char **cursor);
int no_more(char *cursor);
int user_id(const char *name);
struct client *online(int id);
int friends(int first, int second);
static int valid_name(const char *name);
static int valid_password(const char *text);
static void presence(struct client *client, const char *state);
void app_disconnect(struct client *client);
static int account_command(struct client *client, const char *command, char *args);
static int friendship_command(struct client *client, const char *command, char *args);
int app_init(const char *path);
void app_close(void);
void app_tick(void);
int app_handle(const char *line, void *context);
int direct_command(struct client *client, const char *command, char *args);
static void stop_server(int signo);
static void remove_client(struct client *client);
static struct client *add_client(int fd);
static void accept_client(int listener);
int main(int argc, char **argv);

/* 5. Biến dùng chung của chương trình. */
static FILE *log_file;

static struct account users[MAX_USERS + 1];

static int total_users;

static unsigned char friend_table[MAX_USERS + 1][MAX_USERS + 1];

static unsigned char requests[MAX_USERS + 1][MAX_USERS + 1];

/* Tham khảo select_server.c và pthread_chatroom.c trong mxngocqb/IT4062.
 * Xem docs/NGUON_THAM_KHAO.md để biết phiên bản nguồn và các phần đã điều chỉnh. */

struct client clients[MAX_CLIENTS];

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

/* Dùng đồng hồ đơn điệu để tính timeout, tránh ảnh hưởng khi giờ hệ thống thay đổi. */
time_t monotonic_seconds(void)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) < 0)
        return 0;
    return now.tv_sec;
}

/* Đọc timeout từ biến môi trường; giá trị sai sẽ dùng giá trị mặc định. */
int setting_seconds(const char *name, int fallback)
{
    const char *value = getenv(name);
    if (!value || !*value) return fallback;
    for (const char *p = value; *p; ++p)
        if (*p < '0' || *p > '9') return fallback;
    char *end;
    errno = 0;
    long seconds = strtol(value, &end, 10);
    if (errno || *end || seconds < 1 || seconds > 86400) return fallback;
    return (int)seconds;
}

/* Mở file log ở chế độ nối thêm và đẩy dữ liệu theo từng dòng. */
int audit_init(void)
{
    const char *path = getenv("CHAT_LOG");
    log_file = fopen(path && *path ? path : "server.log", "a");
    if (!log_file) {
        perror("audit log");
        return -1;
    }
    setvbuf(log_file, NULL, _IOLBF, 0);
    return 0;
}

/* Đóng file log nếu đã mở thành công. */
void audit_close(void)
{
    if (log_file)
        fclose(log_file);
    log_file = NULL;
}

/* Ghi loại sự kiện và thông tin phiên; không ghi nội dung trao đổi hay mật khẩu. */
void audit(const char *event, const struct client *client)
{
    if (!log_file)
        return;
    time_t now = time(NULL);
    struct tm utc;
    char timestamp[32] = "unknown";
    if (gmtime_r(&now, &utc))
        strftime(timestamp, sizeof(timestamp), "%Y-%m-%dT%H:%M:%SZ", &utc);
    /* Tên sự kiện là hằng số; tên tài khoản đã được kiểm tra khi đăng ký.
     * Không ghi dòng lệnh, nội dung tin, mật khẩu, salt hay giá trị băm vào log. */
    fprintf(log_file, "%s event=%s fd=%d user=%s\n", timestamp, event,
            client ? client->fd : -1,
            client && client->username[0] ? client->username : "-");
}

/* Xếp phản hồi vào hàng đợi của socket để vòng select() gửi khi sẵn sàng. */
int reply(struct client *client, const char *format, ...)
{
    char line[LINE_MAX_BYTES + 1];
    va_list arguments;
    va_start(arguments, format);
    int n = vsnprintf(line, sizeof(line), format, arguments);
    va_end(arguments);
    if (client->output.used == 0)
        client->write_progress = monotonic_seconds();
    if (n < 0 || (size_t)n >= sizeof(line) || queue_line(&client->output, line) < 0) {
        client->failed = 1;
        return -1;
    }
    return 0;
}

/* Tách từng tham số trong bản sao dòng lệnh, không sửa dữ liệu gốc của parser. */
char *next_token(char **cursor)
{
    while (**cursor == ' ')
        ++*cursor;
    if (!**cursor)
        return NULL;
    char *start = *cursor;
    while (**cursor && **cursor != ' ')
        ++*cursor;
    if (**cursor)
        *(*cursor)++ = '\0';
    return start;
}

int no_more(char *cursor)
{
    while (*cursor == ' ')
        ++cursor;
    return !*cursor;
}

int user_id(const char *name)
{
    if (name)
        for (int id = 1; id <= total_users; ++id)
            if (!strcmp(users[id].name, name))
                return id;
    return 0;
}

struct client *online(int id)
{
    for (int i = 0; i < MAX_CLIENTS; ++i)
        if (clients[i].fd >= 0 && !clients[i].closing && !clients[i].failed && clients[i].user_id == id)
            return &clients[i];
    return NULL;
}

int friends(int first, int second)
{
    return first > 0 && first <= total_users && second > 0 && second <= total_users && friend_table[first][second];
}

static int valid_name(const char *name)
{
    if (!name || strlen(name) < 3 || strlen(name) > USERNAME_MAX)
        return 0;
    for (const char *p = name; *p; ++p)
        if (!((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '_'))
            return 0;
    return 1;
}

static int valid_password(const char *text)
{
    return text && strlen(text) >= 8 && strlen(text) <= 128;
}

/* Chỉ gửi ONLINE/OFFLINE cho bạn bè của người đang thay đổi trạng thái. */
static void presence(struct client *client, const char *state)
{
    for (int id = 1; id <= total_users; ++id)
        if (friends(client->user_id, id)) {
            struct client *peer = online(id);
            if (peer) reply(peer, "EVENT %s %s", state, client->username);
        }
}

void app_disconnect(struct client *client)
{
    if (client->user_id) {
        presence(client, "OFFLINE");
        audit("LOGOUT", client);
        client->user_id = 0;
        client->username[0] = '\0';
    }
}

/* Đăng ký, đăng nhập, đăng xuất và đổi mật khẩu bằng dữ liệu RAM. */
static int account_command(struct client *client, const char *command, char *args)
{
    if (!strcmp(command, "LOGOUT")) {
        if (!no_more(args))
            return reply(client, "400 SYNTAX");
        if (!client->user_id)
            return reply(client, "401 LOGIN REQUIRED");
        app_disconnect(client);
        return reply(client, "100 LOGGED OUT");
    }
    if (strcmp(command, "REGISTER") && strcmp(command, "LOGIN") && strcmp(command, "PASSWD"))
        return 2;
    char *first = next_token(&args), *second = next_token(&args);
    if (!first || !second || !no_more(args))
        return reply(client, "400 SYNTAX");
    if (!strcmp(command, "PASSWD")) {
        if (!client->user_id)
            return reply(client, "401 LOGIN REQUIRED");
        if (!valid_password(second))
            return reply(client, "400 PASSWORD LENGTH 8..128");
        if (strcmp(users[client->user_id].password, first)) {
            audit("PASSWORD_CHANGE_FAILED", client);
            if (++client->login_failures >= 5) client->closing = 1;
            return reply(client, "403 BAD CREDENTIALS");
        }
        client->login_failures = 0;
        strcpy(users[client->user_id].password, second);
        return reply(client, "100 PASSWORD CHANGED");
    }
    if (client->user_id)
        return reply(client, "409 ALREADY LOGGED IN");
    if (!valid_name(first) || !valid_password(second))
        return reply(client, "400 INVALID ACCOUNT INPUT");
    int id = user_id(first);
    if (!strcmp(command, "REGISTER")) {
        if (id)
            return reply(client, "409 USER EXISTS");
        if (total_users == MAX_USERS)
            return reply(client, "507 ACCOUNT LIMIT");
        ++total_users;
        strcpy(users[total_users].name, first);
        strcpy(users[total_users].password, second);
        audit("REGISTER", client);
        return reply(client, "100 REGISTERED");
    }
    if (!id || strcmp(users[id].password, second)) {
        audit("LOGIN_FAILED", client);
        if (++client->login_failures >= 5) client->closing = 1;
        return reply(client, "403 BAD CREDENTIALS");
    }
    client->login_failures = 0;
    if (online(id))
        return reply(client, "409 ACCOUNT ONLINE");
    client->user_id = id;
    strcpy(client->username, first);
    reply(client, "100 LOGGED IN %s", first);
    presence(client, "ONLINE");
    audit("LOGIN", client);
    return 0;
}

/* requests[a][b]: a mời b. friend_table luôn được cập nhật ở cả hai chiều. */
static int friendship_command(struct client *client, const char *command, char *args)
{
    int me = client->user_id;
    if (!strcmp(command, "FRIENDS") || !strcmp(command, "REQUESTS")) {
        if (!no_more(args))
            return reply(client, "400 SYNTAX");
        for (int id = 1; id <= total_users; ++id) {
            if (!strcmp(command, "FRIENDS") && friends(me, id))
                reply(client, "ITEM FRIEND %s %s", users[id].name, online(id) ? "ONLINE" : "OFFLINE");
            else if (!strcmp(command, "REQUESTS") && requests[id][me])
                reply(client, "ITEM REQUEST %s", users[id].name);
        }
        return reply(client, "100 END");
    }
    if (strcmp(command, "ADD") && strcmp(command, "ACCEPT") && strcmp(command, "REJECT") && strcmp(command, "UNFRIEND"))
        return 2;
    char *name = next_token(&args);
    if (!name || !no_more(args))
        return reply(client, "400 SYNTAX");
    int target = user_id(name);
    if (!target)
        return reply(client, "404 NO USER");
    if (target == me)
        return reply(client, "400 SELF REQUEST");
    struct client *peer = online(target);
    if (!strcmp(command, "UNFRIEND")) {
        if (!friends(me, target))
            return reply(client, "404 NOT FRIENDS");
        friend_table[me][target] = friend_table[target][me] = 0;
        if (peer) reply(peer, "EVENT UNFRIENDED %s", client->username);
        return reply(client, "100 UNFRIENDED");
    }
    if (friends(me, target))
        return reply(client, "409 ALREADY FRIENDS");
    if (!strcmp(command, "ADD")) {
        if (requests[me][target] || requests[target][me])
            return reply(client, "409 INVITATION EXISTS");
        requests[me][target] = 1;
        if (peer) reply(peer, "EVENT FRIEND_REQUEST %s", client->username);
        return reply(client, "100 INVITED");
    }
    if (!requests[target][me])
        return reply(client, "404 NO INVITATION");
    requests[target][me] = 0;
    if (!strcmp(command, "ACCEPT")) friend_table[me][target] = friend_table[target][me] = 1;
    if (peer) reply(peer, "EVENT FRIEND_%s %s", !strcmp(command, "ACCEPT") ? "ACCEPTED" : "REJECTED", client->username);
    return reply(client, !strcmp(command, "ACCEPT") ? "100 ACCEPTED" : "100 REJECTED");
}

int app_init(const char *path)
{
    (void)path;
    if (audit_init() < 0)
        return -1;
    total_users = 0;
    memset(users, 0, sizeof(users));
    memset(friend_table, 0, sizeof(friend_table));
    memset(requests, 0, sizeof(requests));
    audit("SERVER_START", NULL);
    return 0;
}

void app_close(void)
{
    memset(users, 0, sizeof(users));
    audit("SERVER_STOP", NULL);
    audit_close();
}

void app_tick(void) { }

/* Sau bước tài khoản, các lệnh còn lại phải có phiên đăng nhập hợp lệ. */
int app_handle(const char *line, void *context)
{
    struct client *client = context;
    if (client->closing)
        return 1;
    for (const unsigned char *p = (const unsigned char *)line; *p; ++p)
        if (*p < 32 || *p == 127)
            return reply(client, "400 CONTROL CHARACTER");
    if (!strcmp(line, "PING"))
        return reply(client, "100 PONG");
    if (!strcmp(line, "QUIT")) {
        reply(client, "100 BYE");
        app_disconnect(client);
        client->closing = 1;
        return 1;
    }
    char copy[LINE_MAX_BYTES + 1];
    strcpy(copy, line);
    char *args = copy, *command = next_token(&args);
    if (!command)
        return reply(client, "400 UNKNOWN COMMAND");
    int result = account_command(client, command, args);
    if (result != 2)
        return client->closing && result == 0 ? 1 : result;
    if (!client->user_id)
        return reply(client, "401 LOGIN REQUIRED");
    result = friendship_command(client, command, args);
    if (result != 2)
        return result;
    result = direct_command(client, command, args);
    if (result != 2)
        return result;
    return reply(client, "400 UNKNOWN COMMAND");
}

/* Chat riêng chỉ dành cho người đang trực tuyến; danh tính người gửi lấy từ phiên đăng nhập. */
int direct_command(struct client *client, const char *command, char *args)
{
    int ending = strcmp(command, "ENDCHAT") == 0;
    if (strcmp(command, "MSG") != 0 && !ending)
        return 2;
    char *name = next_token(&args);
    while (*args == ' ')
        ++args;
    if (!name || (ending ? !no_more(args) : (!*args || strlen(args) > MESSAGE_MAX)))
        return reply(client, "400 SYNTAX OR MESSAGE LENGTH");
    int target = user_id(name);
    if (!target)
        return reply(client, "404 NO USER");
    if (!friends(client->user_id, target))
        return reply(client, "403 FRIEND REQUIRED");
    struct client *peer = online(target);
    if (!peer)
        return reply(client, "409 USER OFFLINE");
    int result = ending ? reply(peer, "EVENT CHAT_ENDED %s", client->username) :
                          reply(peer, "EVENT DM %s %s", client->username, args);
    if (result < 0)
        return reply(client, "503 RECIPIENT TOO SLOW");
    audit(ending ? "CHAT_ENDED" : "DIRECT_MESSAGE", client);
    /* SENT chỉ xác nhận server đã xếp tin vào hàng đợi, chưa chứng minh người nhận đã nhận hoặc đọc. */
    return reply(client, ending ? "100 CHAT ENDED" : "100 SENT");
}

/* Hàm xử lý tín hiệu chỉ đặt cờ; vòng lặp chính sẽ đóng socket và dọn tài nguyên. */
static void stop_server(int signo)
{
    (void)signo;
    stopping = 1;
}

/* Thông báo trạng thái nếu có phiên đăng nhập, đóng socket và trả ô về trạng thái trống. */
static void remove_client(struct client *client)
{
    app_disconnect(client);
    audit("DISCONNECT", client);
    fprintf(stderr, "Disconnected fd=%d\n", client->fd);
    close(client->fd);
    memset(client, 0, sizeof(*client));
    client->fd = -1;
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
            clients[i].last_activity = monotonic_seconds();
            clients[i].write_progress = monotonic_seconds();
            audit("CONNECT", &clients[i]);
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

/* 7. Điểm bắt đầu chương trình. */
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
    if (app_init(NULL) < 0) {
        fprintf(stderr, "Cannot initialize application\n");
        app_close();
        close(listener);
        return EXIT_FAILURE;
    }
    for (size_t i = 0; i < MAX_CLIENTS; ++i)
        clients[i].fd = -1;
    fprintf(stderr, "Listening on %s:%u (select, max %d clients)\n",
            argv[1], (unsigned)port, MAX_CLIENTS);
    int idle_seconds = setting_seconds("CHAT_IDLE_SECONDS", 900);
    int guest_seconds = setting_seconds("CHAT_GUEST_SECONDS", 120);
    int write_seconds = setting_seconds("CHAT_WRITE_SECONDS", 30);
    int status = EXIT_SUCCESS;
    while (!stopping) {
        app_tick();
        fd_set reads, writes;
        FD_ZERO(&reads);
        FD_ZERO(&writes);
        FD_SET(listener, &reads);
        int maxfd = listener;
        for (size_t i = 0; i < MAX_CLIENTS; ++i) {
            struct client *client = &clients[i];
            if (client->fd < 0)
                continue;
            time_t now = monotonic_seconds();
            if (now - client->last_activity >= (client->user_id ? idle_seconds : guest_seconds)) {
                audit("IDLE_TIMEOUT", client);
                remove_client(client);
                continue;
            }
            if (client->output.used && now - client->write_progress >= write_seconds) {
                audit("WRITE_TIMEOUT", client);
                remove_client(client);
                continue;
            }
            if (client->failed) {
                audit("OUTPUT_OVERFLOW", client);
                remove_client(client);
                continue;
            }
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
                    client->last_activity = monotonic_seconds();
                    if (line_feed(&client->input, buffer, (size_t)count,
                                  app_handle, client) < 0) {
                        audit("INVALID_FRAME", client);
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
            size_t before_write = client->output.used;
            if (FD_ISSET(client->fd, &writes) &&
                flush_queue(client->fd, &client->output) < 0) {
                remove_client(client);
                continue;
            }
            if (client->output.used < before_write || client->output.used == 0)
                client->write_progress = monotonic_seconds();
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
    app_close();
    return status;
}
