
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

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

#define LINE_MAX_BYTES 4096
#define OUT_CAPACITY 16384



struct line_reader {
    char data[LINE_MAX_BYTES + 2];
    size_t used;
};

struct out_queue {
    char data[OUT_CAPACITY];
    size_t used;
};


typedef int (*line_callback)(const char *line, void *context);



#define SENT_MAX 64

/* Loại lệnh đã gửi, dùng để ghi chú dòng "200 END" kết thúc danh sách nào. */
enum reply_kind { REPLY_OTHER, REPLY_FRIENDS, REPLY_REQUESTS, REPLY_GROUPS, REPLY_MEMBERS, REPLY_WHO,
                  REPLY_LOGIN_REQUESTS };

struct client_state {
    struct out_queue output;
    int input_done;
    char username[25]; /* Danh tính nhận từ phản hồi LOGIN, không lấy từ lệnh người dùng. */
    unsigned char sent[SENT_MAX]; /* Hàng đợi vòng: server trả lời từng lệnh theo đúng thứ tự gửi. */
    size_t sent_head, sent_count;
    int sent_overflow; /* Gửi quá SENT_MAX lệnh chưa có trả lời thì thôi ghi chú để tránh ghi sai. */
    size_t list_items; /* Số dòng ITEM đã nhận của danh sách hiện tại. */
};

int line_feed(struct line_reader *reader, const char *data, size_t length, line_callback callback,
    void *context);
int queue_line(struct out_queue *queue, const char *line);
int parse_port(const char *text, unsigned short *port);
int set_nonblocking(int fd);
int flush_queue(int fd, struct out_queue *queue);
static int print_line(const char *line, void *context);
static int submit_input(char *line, struct client_state *state);
static int submit_ping(struct client_state *state);
static int submit_echo(const char *text, struct client_state *state);
static int request_disconnect(struct client_state *state);
static void normalize_command(char *line);
static void show_help(void);
static int valid_private_input(const char *line);
static void display_event(const char *line);
static int refresh_users_after_join(const char *line, struct client_state *state);
static void display_account_event(const char *line);
static int valid_account_name(const char *name);
static int validate_account_input(const char *line);
static int validate_friend_input(const char *line);
static void display_friend_event(const char *line);
static int validate_message_input(const char *line);
static int connect_with_timeout(int fd, const struct sockaddr_in *server);
static void stop_client(int signo);
static int process_stop_request(struct client_state *state);
static void update_session_identity(const char *line, struct client_state *state);
static void show_session_status(const struct client_state *state);
static int start_shutdown_deadline(time_t *deadline);
static int shutdown_has_expired(time_t deadline);
static int parse_connect_timeout(const char *text, int *seconds);
static void show_client_usage(const char *program);
static int validate_group_overview(const char *line);
static int validate_group_invitation(const char *line);
static int validate_group_kick(const char *line);
static int validate_group_leave(const char *line);
static int validate_group_message(const char *line);
static int display_group_invitation(const char *line);
static int display_group_kick(const char *line);
static int display_group_lifecycle(const char *line);
static int display_group_message(const char *line);
static void display_group_event(const char *line);
static int validate_group_input(const char *line);
static int validate_offline_input(const char *line);
static int handle_offline_event(const char *line, struct client_state *state);
static int send_command(struct client_state *state, const char *line);
static int queue_command(struct client_state *state, const char *line, enum reply_kind kind);
static int request_pending_invites(const char *line, struct client_state *state);
static const char *finish_reply(const char *line, struct client_state *state, size_t *items);
int main(int argc, char **argv);

static int connect_timeout_seconds = 5;
static volatile sig_atomic_t stopping;
/* Dấu nhắc "> " chỉ bật khi stdin và stdout là terminal, để script và test không bị lẫn ký tự. */
static int prompt_enabled;
static int prompt_visible;


static int validate_offline_input(const char *line)
{
    char copy[LINE_MAX_BYTES + 1];
    strcpy(copy, line);
    char *save;
    char *command = strtok_r(copy, " ", &save);
    if (!command)
        return 1;
    if (!strcmp(command, "INBOX") || !strcmp(command, "FETCH"))
        return !strtok_r(NULL, " ", &save);
    if (strcmp(command, "ACK"))
        return 1;
    char *id = strtok_r(NULL, " ", &save);
    if (!id || !*id || strtok_r(NULL, " ", &save))
        return 0;
    for (const char *p = id; *p; ++p)
        if (*p < '0' || *p > '9')
            return 0;
    errno = 0;
    unsigned long value = strtoul(id, NULL, 10);
    return !errno && value != 0;
}

/* ACK chỉ xác nhận client đã nhận frame, không chứng minh người dùng đã đọc.
 * Đang dừng/half-close thì không xếp ACK, để server giữ tin cho lần đăng nhập sau. */
static int handle_offline_event(const char *line, struct client_state *state)
{
    if (strncmp(line, "EVENT OFFLINE_MSG ", 18))
        return 0;
    const char *text = line + 18;
    const char *end_id = strchr(text, ' ');
    if (!end_id || end_id == text)
        return -1;
    for (const char *p = text; p < end_id; ++p)
        if (*p < '0' || *p > '9')
            return -1;
    errno = 0;
    unsigned long id = strtoul(text, NULL, 10);
    if (errno || !id)
        return -1;
    printf("[Tin cho #%lu] %s\n", id, end_id + 1);
    if (!state->input_done) {
        char ack[64];
        snprintf(ack, sizeof(ack), "ACK %lu", id);
        if (send_command(state, ack) < 0)
            return -1;
    }
    return 1;
}

static int validate_group_input(const char *line)
{
    if (strlen(line) > LINE_MAX_BYTES)
        return 0;
    return validate_group_overview(line) &&
           validate_group_invitation(line) &&
           validate_group_kick(line) &&
           validate_group_leave(line) &&
           validate_group_message(line);
}

static void display_group_event(const char *line)
{
    if (display_group_invitation(line))
        return;
    if (display_group_kick(line))
        return;
    if (display_group_lifecycle(line))
        return;
    if (display_group_message(line))
        return;
    display_friend_event(line);
}

static int display_group_message(const char *line)
{
    if (!strncmp(line, "EVENT GROUP_MSG ", 16)) {
        printf("[Tin nhan nhom] %s\n", line + 16);
        return 1;
    }
    return 0;
}

static int display_group_lifecycle(const char *line)
{
    if (!strncmp(line, "EVENT GROUP_LEFT ", 17) || !strncmp(line, "EVENT GROUP_OWNER ", 18)) {
        printf("[Nhom] %s\n", line + 6);
        return 1;
    }
    return 0;
}

static int display_group_kick(const char *line)
{
    if (!strncmp(line, "EVENT GROUP_KICKED ", 19)) {
        printf("[Nhom] %s\n", line + 6);
        return 1;
    }
    return 0;
}

static int display_group_invitation(const char *line)
{
    if (!strncmp(line, "EVENT GROUP_INVITED ", 20) || !strncmp(line, "EVENT GROUP_JOINED ", 19)) {
        printf("[Nhom] %s\n", line + 6);
        return 1;
    }
    return 0;
}

static int validate_group_message(const char *line)
{
    char copy[LINE_MAX_BYTES + 1];
    strcpy(copy, line);
    char *save;
    char *command = strtok_r(copy, " ", &save);
    if (!command || strcmp(command, "GMSG"))
        return 1;
    char *name = strtok_r(NULL, " ", &save);
    if (!name || !valid_account_name(name))
        return 0;
    while (*save == ' ')
        ++save;
    return *save && strlen(save) <= 1000;
}

static int validate_group_leave(const char *line)
{
    char copy[LINE_MAX_BYTES + 1];
    strcpy(copy, line);
    char *save;
    char *command = strtok_r(copy, " ", &save);
    if (!command || strcmp(command, "GLEAVE"))
        return 1;
    char *name = strtok_r(NULL, " ", &save);
    return name && valid_account_name(name) && !strtok_r(NULL, " ", &save);
}

static int validate_group_kick(const char *line)
{
    char copy[LINE_MAX_BYTES + 1];
    strcpy(copy, line);
    char *save;
    char *command = strtok_r(copy, " ", &save);
    if (!command || strcmp(command, "GKICK"))
        return 1;
    char *name = strtok_r(NULL, " ", &save);
    char *target = strtok_r(NULL, " ", &save);
    return name && target && valid_account_name(name) && valid_account_name(target) &&
           !strtok_r(NULL, " ", &save);
}

static int validate_group_invitation(const char *line)
{
    char copy[LINE_MAX_BYTES + 1];
    strcpy(copy, line);
    char *save;
    char *command = strtok_r(copy, " ", &save);
    if (!command || (strcmp(command, "GINVITE") && strcmp(command, "GJOIN") && strcmp(command, "GREJECT")))
        return 1;
    char *name = strtok_r(NULL, " ", &save);
    if (!name || !valid_account_name(name))
        return 0;
    if (!strcmp(command, "GINVITE")) {
        char *target = strtok_r(NULL, " ", &save);
        if (!target || !valid_account_name(target))
            return 0;
    }
    return !strtok_r(NULL, " ", &save);
}

static int validate_group_overview(const char *line)
{
    char copy[LINE_MAX_BYTES + 1];
    strcpy(copy, line);
    char *save;
    char *command = strtok_r(copy, " ", &save);
    if (!command)
        return 1;
    if (!strcmp(command, "GROUPS"))
        return !strtok_r(NULL, " ", &save);
    if (strcmp(command, "GCREATE") && strcmp(command, "GMEMBERS"))
        return 1;
    char *name = strtok_r(NULL, " ", &save);
    return name && valid_account_name(name) && !strtok_r(NULL, " ", &save);
}

/* Giải thích cách chạy bản tổng hợp và các giới hạn chờ. */
static void show_client_usage(const char *program)
{
    fprintf(stderr, "Usage: %s <server-ipv4> <port 1..65535> [connect-timeout 1..30]\n", program);
    fprintf(stderr, "Default connect timeout: 5 seconds; shutdown timeout: 5 seconds\n");
}

/* Cấu hình connect timeout trong khoảng 1..30 giây, từ chối số sai hoặc thừa ký tự. */
static int parse_connect_timeout(const char *text, int *seconds)
{
    unsigned short value;
    if (parse_port(text, &value) < 0 || value > 30)
        return -1;
    *seconds = (int)value;
    return 0;
}

/* Đồng hồ đơn điệu tránh timeout sai khi giờ hệ thống bị chỉnh. */
static int shutdown_has_expired(time_t deadline)
{
    struct timespec now;
    return clock_gettime(CLOCK_MONOTONIC, &now) < 0 || now.tv_sec >= deadline;
}

/* Tính hạn chờ đóng sau khi đã gửi hết và half-close chiều ghi. */
static int start_shutdown_deadline(time_t *deadline)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) < 0)
        return -1;
    *deadline = now.tv_sec + 5;
    return 0;
}

/* Lệnh /status chỉ hiển thị trạng thái cục bộ, không tạo frame mạng. */
static void show_session_status(const struct client_state *state)
{
    printf("Session: %s\n", state->username[0] ? state->username : "not logged in");
    printf("Pending bytes: %zu; input: %s\n", state->output.used,
           state->input_done ? "closed" : "open");
}

/* Theo dõi danh tính theo xác nhận của server. */
static void update_session_identity(const char *line, struct client_state *state)
{
    if (!strncmp(line, "200 LOGGED IN ", 14))
        snprintf(state->username, sizeof(state->username), "%.24s", line + 14);
    else if (!strcmp(line, "200 LOGGED OUT"))
        state->username[0] = '\0';
}

/* Xử lý Ctrl+C tại vòng chính, không gọi hàm socket trong signal handler. */
static int process_stop_request(struct client_state *state)
{
    if (!stopping || state->input_done)
        return 0;
    return request_disconnect(state);
}

/* Hàm nhận tín hiệu chỉ đặt cờ; vòng select sẽ xếp QUIT và dọn socket. */
static void stop_client(int signo)
{
    (void)signo;
    stopping = 1;
}

/* Kết nối không chặn, kiểm tra SO_ERROR sau select và giới hạn thời gian chờ. */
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

/* Đồng bộ bạn bè/lời mời sau LOGIN và khi quan hệ hoặc trạng thái bạn bè thay đổi. */

/* Tách tên người nhận, giữ nội dung có dấu cách và chặn tin rỗng/quá 1000 byte. */
static int validate_message_input(const char *line)
{
    char copy[LINE_MAX_BYTES + 1];
    strcpy(copy, line);
    char *save;
    char *command = strtok_r(copy, " ", &save);
    if (!command || strcmp(command, "MSG"))
        return 1;
    char *target = strtok_r(NULL, " ", &save);
    if (!target || !valid_account_name(target))
        return 0;
    while (*save == ' ')
        ++save;
    return *save && strlen(save) <= 1000;
}

/* Bổ sung cách hiển thị kết quả kết bạn và hủy bạn. */
static void display_friend_event(const char *line)
{
    if (strncmp(line, "EVENT FRIEND_ACCEPTED ", 22) == 0)
        printf("[Da chap nhan ket ban] %s\n", line + 22);
    else if (strncmp(line, "EVENT FRIEND_REJECTED ", 22) == 0)
        printf("[Da tu choi ket ban] %s\n", line + 22);
    else if (strncmp(line, "EVENT UNFRIENDED ", 17) == 0)
        printf("[Da huy ket ban] %s\n", line + 17);
    else
        display_account_event(line);
}

/* Kiểm tra riêng cú pháp lệnh bạn bè, bao gồm tham số thừa và tên không hợp lệ. */
static int validate_friend_input(const char *line)
{
    char copy[LINE_MAX_BYTES + 1];
    strcpy(copy, line);
    char *save;
    char *command = strtok_r(copy, " ", &save);
    if (!command)
        return 1;
    if (!strcmp(command, "FRIENDS") || !strcmp(command, "REQUESTS"))
        return strtok_r(NULL, " ", &save) == NULL;
    if (strcmp(command, "ADD") && strcmp(command, "ACCEPT") &&
        strcmp(command, "REJECT") && strcmp(command, "UNFRIEND") && strcmp(command, "ENDCHAT"))
        return 1;
    char *target = strtok_r(NULL, " ", &save);
    return target && valid_account_name(target) && !strtok_r(NULL, " ", &save);
}

/* Kiểm tra REGISTER/LOGIN/PASSWD/LOGOUT trước khi xếp frame, cho phép nhập lại khi sai. */
static int validate_account_input(const char *line)
{
    char copy[LINE_MAX_BYTES + 1];
    strcpy(copy, line);
    char *save;
    char *command = strtok_r(copy, " ", &save);
    if (!command)
        return 1;
    int password_change = strcmp(command, "PASSWD") == 0;
    if (strcmp(command, "REGISTER") && strcmp(command, "LOGIN") && !password_change) {
        if (!strcmp(command, "LOGOUT"))
            return strtok_r(NULL, " ", &save) == NULL;
        return 1;
    }
    char *first = strtok_r(NULL, " ", &save);
    char *second = strtok_r(NULL, " ", &save);
    if (!first || !second || strtok_r(NULL, " ", &save))
        return 0;
    if (strlen(second) < 8 || strlen(second) > 128)
        return 0;
    return password_change ? strlen(first) >= 8 && strlen(first) <= 128 : valid_account_name(first);
}

/* Kiểm tra tên tài khoản đúng giới hạn và tập ký tự của server. */
static int valid_account_name(const char *name)
{
    size_t length = strlen(name);
    if (length < 3 || length > 24)
        return 0;
    for (const char *p = name; *p; ++p)
        if (!((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '_'))
            return 0;
    return 1;
}

/* Hiển thị lời mời, tin nhắn tài khoản; các sự kiện cũ vẫn dùng display_event(). */
static void display_account_event(const char *line)
{
    if (strncmp(line, "EVENT FRIEND_REQUEST ", 21) == 0)
        printf("[Loi moi ket ban] %s\n", line + 21);
    else if (strncmp(line, "EVENT DM ", 9) == 0)
        printf("[Tin nhan tai khoan] %s\n", line + 9);
    else if (strncmp(line, "EVENT CHAT_ENDED ", 17) == 0)
        printf("[Ket thuc chat] %s\n", line + 17);
    else
        display_event(line);
}

/* Sau JOIN thành công, yêu cầu WHO nếu người dùng chưa yêu cầu thoát. */
static int refresh_users_after_join(const char *line, struct client_state *state)
{
    if (strcmp(line, "200 JOINED") != 0 || state->input_done)
        return 0;
    if (send_command(state, "WHO") < 0) {
        fprintf(stderr, "Khong du cho de lay danh sach online\n");
        return -1;
    }
    return 0;
}

/* Phân biệt tin nhắn riêng, người rời kết nối và các sự kiện khác. */
static void display_event(const char *line)
{
    if (strncmp(line, "EVENT PMSG ", 11) == 0)
        printf("[Tin nhan rieng] %s\n", line + 11);
    else if (strncmp(line, "EVENT LEFT ", 11) == 0)
        printf("[Roi ket noi] %s\n", line + 11);
    else
        printf("[Thong bao] %s\n", line + 6);
}

static int valid_private_input(const char *line)
{
    if (strcmp(line, "PMSG") == 0)
        return 0;
    if (strncmp(line, "PMSG ", 5) != 0)
        return 1;
    const char *body = strchr(line + 5, ' ');
    return body && body > line + 5 && body[1] && strlen(body + 1) <= 1000;
}

/* Hiển thị hướng dẫn cục bộ, không gửi lệnh HELP lên server. */
static void show_help(void)
{
    static const struct {
        const char *command;
        const char *description;
    } rows[] = {
        {NULL, "KET NOI VA PHIEN"},
        {"/help", "Xem bang lenh"},
        {"/ping", "Kiem tra ket noi"},
        {"/echo TEXT", "Yeu cau server tra lai noi dung"},
        {"/status", "Xem trang thai phien"},
        {"/quit", "Gui het du lieu va thoat"},
        {NULL, "TAI KHOAN"},
        {"/register NAME PASS", "Dang ky tai khoan"},
        {"/login NAME PASS", "Dang nhap"},
        {"/logout", "Dang xuat"},
        {"/passwd OLD NEW", "Doi mat khau"},
        {NULL, "BAN BE VA TIN RIENG"},
        {"/add NAME", "Gui loi moi ket ban"},
        {"/requests", "Xem loi moi da nhan"},
        {"/accept NAME", "Chap nhan loi moi"},
        {"/reject NAME", "Tu choi loi moi"},
        {"/unfriend NAME", "Huy ket ban"},
        {"/friends", "Xem ban be va trang thai"},
        {"/msg NAME TEXT", "Gui tin rieng; luu cho neu ban offline"},
        {"/endchat NAME", "Ket thuc cuoc chat rieng"},
        {NULL, "NHOM CHAT"},
        {"/gcreate GROUP", "Tao nhom"},
        {"/groups", "Xem nhom cua ban"},
        {"/gmembers GROUP", "Xem thanh vien"},
        {"/ginvite GROUP NAME", "Chu nhom moi thanh vien"},
        {"/gjoin GROUP", "Chap nhan loi moi vao nhom"},
        {"/greject GROUP", "Tu choi loi moi vao nhom"},
        {"/gkick GROUP NAME", "Chu nhom xoa thanh vien"},
        {"/gleave GROUP", "Roi nhom; chuyen chu neu can"},
        {"/gmsg GROUP TEXT", "Gui tin toi thanh vien online"},
        {NULL, "TIN NHAN OFFLINE"},
        {"/inbox", "Dem tin chua xac nhan"},
        {"/fetch", "Yeu cau gui lai tin chua ACK"},
        {"/ack ID", "Xac nhan tin theo ma"},
        {NULL, "CHE DO NICKNAME TAM"},
        {"/join NAME", "Dat nickname tam"},
        {"/who", "Xem nickname dang online"},
        {"/pmsg NAME TEXT", "Gui tin rieng bang nickname tam"},
    };
    const char *border = "+--------------------------+-------------------------------------------------+";
    puts(border);
    printf("| %-24s | %-47s |\n", "LENH", "CHUC NANG");
    for (size_t i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i) {
        if (rows[i].command == NULL) {
            puts(border);
            printf("| %-74s |\n", rows[i].description);
        } else {
            printf("| %-24s | %-47s |\n", rows[i].command, rows[i].description);
        }
    }
    puts(border);
    puts("Ten: 3..24 ky tu a-z, 0-9, _. Mat khau: 8..128 byte, khong dau cach.");
    puts("Tin nhan: 1..1000 byte. LOGIN nhan tin cho; client tu gui ACK.");
    puts("Tin chua ACK co the gui lai. Khoi dong lai server se mat du lieu RAM.");
    fflush(stdout);
}

/* Chuyển tên lệnh sau dấu / sang chữ hoa, giữ nguyên các tham số. */
static void normalize_command(char *line)
{
    if (line[0] != '/')
        return;
    memmove(line, line + 1, strlen(line));
    for (char *p = line; *p && *p != ' '; ++p)
        if (*p >= 'a' && *p <= 'z')
            *p = (char)(*p - 'a' + 'A');
}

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

/* Xử lý một dòng hoàn chỉnh từ server và in ngay ra terminal. */
/* In dấu nhắc một lần cho mỗi dòng nhập; không in lại khi dấu nhắc đang hiện. */
static void show_prompt(void)
{
    if (!prompt_enabled || prompt_visible)
        return;
    fputs("> ", stdout);
    fflush(stdout);
    prompt_visible = 1;
}

/* Xóa dấu nhắc trên dòng hiện tại để dòng từ server không dính sau "> ". */
static void clear_prompt(void)
{
    if (!prompt_visible)
        return;
    fputs("\r\033[K", stdout);
    fflush(stdout);
    prompt_visible = 0;
}

/* Xếp lệnh vào hàng đợi gửi và nhớ loại lệnh để ghép với dòng trả lời tương ứng. */
static int queue_command(struct client_state *state, const char *line, enum reply_kind kind)
{
    if (queue_line(&state->output, line) < 0)
        return -1;
    if (state->sent_count == SENT_MAX) {
        state->sent_overflow = 1;
        return 0;
    }
    state->sent[(state->sent_head + state->sent_count) % SENT_MAX] = (unsigned char)kind;
    state->sent_count++;
    return 0;
}

static int send_command(struct client_state *state, const char *line)
{
    enum reply_kind kind = REPLY_OTHER;
    if (!strcmp(line, "FRIENDS"))
        kind = REPLY_FRIENDS;
    else if (!strcmp(line, "REQUESTS"))
        kind = REPLY_REQUESTS;
    else if (!strcmp(line, "GROUPS"))
        kind = REPLY_GROUPS;
    else if (!strncmp(line, "GMEMBERS ", 9))
        kind = REPLY_MEMBERS;
    else if (!strcmp(line, "WHO"))
        kind = REPLY_WHO;
    return queue_command(state, line, kind);
}

/* Server chỉ đẩy lời mời cho người đang online, nên sau khi đăng nhập hỏi lại các lời mời đang chờ.
   Danh sách bạn bè thì chỉ hiện khi người dùng gõ /friends. */
static int request_pending_invites(const char *line, struct client_state *state)
{
    if (strncmp(line, "200 LOGGED IN ", 14) || state->input_done)
        return 0;
    return queue_command(state, "REQUESTS", REPLY_LOGIN_REQUESTS);
}

/* Mỗi dòng không phải EVENT/ITEM là trả lời cuối của lệnh cũ nhất. Trả về tên danh sách nếu đó là "200 END". */
static const char *finish_reply(const char *line, struct client_state *state, size_t *items)
{
    static const char *const names[] = {NULL, "Danh sach ban be", "Loi moi ket ban", "Danh sach nhom",
                                        "Thanh vien nhom", "Nickname dang online", "Loi moi ket ban"};
    if (!strncmp(line, "ITEM ", 5)) {
        state->list_items++;
        return NULL;
    }
    *items = state->list_items;
    state->list_items = 0;
    if (state->sent_count == 0)
        return NULL;
    unsigned char kind = state->sent[state->sent_head];
    state->sent_head = (state->sent_head + 1) % SENT_MAX;
    state->sent_count--;
    if (state->sent_overflow || strcmp(line, "200 END"))
        return NULL;
    return names[kind];
}

static int print_line(const char *line, void *context)
{
    struct client_state *state = context;
    clear_prompt();
    update_session_identity(line, state);
    int offline_result = handle_offline_event(line, state);
    if (offline_result != 0) {
        fflush(stdout);
        return offline_result < 0 ? -1 : 0;
    }
    if (refresh_users_after_join(line, state) < 0)
        return -1;
    if (request_pending_invites(line, state) < 0)
        return -1;
    /* Trả lời của REQUESTS tự gửi lúc đăng nhập: in từng lời mời như thông báo, ẩn dòng 200 END. */
    int login_invites = state->sent_count && !state->sent_overflow &&
                        state->sent[state->sent_head] == REPLY_LOGIN_REQUESTS;
    if (strncmp(line, "EVENT ", 6) == 0) {
        display_group_event(line);
    } else if (login_invites && !strncmp(line, "ITEM REQUEST ", 13)) {
        printf("[Loi moi ket ban] %s\n", line + 13);
    } else {
        size_t items = 0;
        const char *list = finish_reply(line, state, &items);
        if (login_invites && list)
            ; /* Không in "200 END" của lệnh người dùng không gõ. */
        else if (list)
            printf("%s (%s: %zu)\n", line, list, items);
        else
            puts(line);
    }
    fflush(stdout);
    return 0;
}

/* Xử lý lệnh cục bộ hoặc đổi lệnh nhập thành thông điệp gửi server. */
/* Lệnh kiểm tra kết nối chỉ xếp một frame; select sẽ gửi khi socket ghi được. */
static int submit_ping(struct client_state *state)
{
    if (send_command(state, "PING") < 0) {
        fprintf(stderr, "Khong du cho de gui PING\n");
        return -1;
    }
    return 0;
}

/* Kiểm tra nội dung và độ dài trước khi dựng frame ECHO. */
static int submit_echo(const char *text, struct client_state *state)
{
    char frame[LINE_MAX_BYTES + 1];
    if (*text == '\0' || strlen(text) > LINE_MAX_BYTES - 5) {
        fprintf(stderr, "Dung: /echo <noi dung>, toi da %d byte\n", LINE_MAX_BYTES - 5);
        return 0; /* Lỗi nhập: người dùng có thể thử lại. */
    }
    snprintf(frame, sizeof(frame), "ECHO %s", text);
    return send_command(state, frame);
}

/* Chỉ dừng đọc bàn phím khi QUIT đã được xếp thành công; vẫn chờ phản hồi server. */
static int request_disconnect(struct client_state *state)
{
    if (send_command(state, "QUIT") < 0)
        return -1;
    state->input_done = 1;
    return 0;
}

static int submit_input(char *line, struct client_state *state)
{
    if (strlen(line) > LINE_MAX_BYTES)
        return -1;
    if (!strcmp(line, "/status")) {
        show_session_status(state);
        return 0;
    }
    if (strcmp(line, "/help") == 0) {
        show_help();
        return 0;
    }
    if (strcmp(line, "/quit") == 0 || strcmp(line, "QUIT") == 0)
        return request_disconnect(state);
    else if (strcmp(line, "/ping") == 0)
        return submit_ping(state);
    if (strcmp(line, "/echo") == 0 || strncmp(line, "/echo ", 6) == 0)
        return submit_echo(line[5] == ' ' ? line + 6 : "", state);
    normalize_command(line);
    if (!validate_offline_input(line)) {
        fprintf(stderr, "Sai lenh offline: /inbox, /fetch hoac /ack ID\n");
        return 0;
    }
    if (!validate_group_input(line)) {
        fprintf(stderr, "Sai cu phap nhom: dung /help de xem huong dan\n");
        return 0;
    }
    if (!validate_account_input(line)) {
        fprintf(stderr, "Sai cu phap tai khoan, ten hoac mat khau\n");
        return 0;
    }
    if (!validate_friend_input(line)) {
        fprintf(stderr, "Sai lenh ban be hoac ten nguoi nhan\n");
        return 0;
    }
    if (!validate_message_input(line)) {
        fprintf(stderr, "MSG can ten hop le va noi dung 1..1000 byte\n");
        return 0;
    }
    if (!valid_private_input(line)) {
        fprintf(stderr, "PMSG can NAME va noi dung 1..1000 byte\n");
        return 0;
    }
    if (*line == '\0')
        return 0;
    if (send_command(state, line) < 0) {
        fprintf(stderr, "Input/output buffer limit reached\n");
        return -1;
    }
    return 0;
}



int main(int argc, char **argv)
{
    unsigned short port;
    if ((argc != 3 && argc != 4) || parse_port(argv[2], &port) < 0) {
        show_client_usage(argv[0]);
        return EXIT_FAILURE;
    }
    if (argc == 4 && parse_connect_timeout(argv[3], &connect_timeout_seconds) < 0) {
        fprintf(stderr, "Connect timeout must be 1..30 seconds\n");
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
    fprintf(stderr, "Connected. Commands: /ping, /quit (or raw protocol lines)\n");
    struct client_state state = {0};
    struct line_reader incoming = {0};
    char input[LINE_MAX_BYTES + 1];
    size_t input_used = 0;
    int write_closed = 0;
    time_t shutdown_deadline = 0;
    int status = EXIT_SUCCESS;
    prompt_enabled = isatty(STDIN_FILENO) && isatty(STDOUT_FILENO);
    while (1) {
        if (write_closed && shutdown_has_expired(shutdown_deadline)) {
            fprintf(stderr, "Shutdown timed out\n");
            status = EXIT_FAILURE;
            break;
        }
        if (process_stop_request(&state) < 0) {
            status = EXIT_FAILURE;
            break;
        }
        if (!state.input_done)
            show_prompt();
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
                clear_prompt();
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
                    prompt_visible = 0; /* Terminal đã xuống dòng sau khi người dùng nhấn Enter. */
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
            if (start_shutdown_deadline(&shutdown_deadline) < 0) {
                perror("clock_gettime");
                status = EXIT_FAILURE;
                break;
            }
        }
    }
    close(fd);
    return status;
}
