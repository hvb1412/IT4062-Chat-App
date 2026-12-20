/* TUẦN 6 — A5: Nhắn tin nhóm online và tin riêng offline trong RAM, có ACK.
 * Bổ sung nhóm chat bằng mảng RAM và giao thức text theo mục 4.3 lecture note; không lưu tin offline.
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
#define MAX_USERS 100
#define USERNAME_MAX 24
#define MESSAGE_MAX 1000
#define MAX_GROUPS 32
#define MAX_GROUP_MEMBERS 16
#define MAX_OFFLINE_MESSAGES 256
#define OFFLINE_PER_USER 32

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

/* Tham khảo select_server.c và pthread_chatroom.c trong mxngocqb/IT4062.
 * Xem docs/NGUON_THAM_KHAO.md để biết phiên bản nguồn và các phần đã điều chỉnh. */


struct client {
    int fd;
    int closing;
    int failed; /* Hàng đợi phản hồi lỗi: đóng riêng kết nối này. */
    time_t write_progress; /* Bắt đầu chờ hoặc lần gửi tiến triển gần nhất. */
    time_t last_activity; /* Đồng hồ đơn điệu: lần cuối nhận dữ liệu. */
    int login_failures; /* Số lần thử sai liên tiếp trong kết nối này. */
    unsigned long offline_cursor; /* Mã tin cuối đã xếp gửi trong phiên này. */
    int user_id; /* 0 nghĩa là chưa đăng nhập tài khoản. */
    char username[USERNAME_MAX + 1];
    char nickname[25];
    struct line_reader input;
    struct out_queue output;
};

/* Tài khoản học tập chỉ lưu trong RAM; khởi động lại server sẽ mất dữ liệu. */
struct account {
    char name[25];
    char password[129];
};

/* Nhóm dùng mã tài khoản, giữ thành viên/lời mời trong RAM dù tài khoản tạm offline.
 * Không lưu nội dung tin nhắn. Mỗi nhóm có một chủ nhóm và tối đa 16 thành viên. */
struct chat_group {
    char name[USERNAME_MAX + 1]; /* Chuỗi rỗng nghĩa là ô chưa dùng. */
    int owner;
    unsigned char members[MAX_USERS + 1];
    unsigned char invitations[MAX_USERS + 1];
};

/* Kho tin chờ có giới hạn trong RAM. id = 0 nghĩa là ô chưa dùng.
 * Chỉ xóa sau ACK của đúng người nhận; ngắt kết nối trước ACK sẽ giao lại. */
struct offline_message {
    unsigned long id;
    int sender;
    int recipient;
    char body[MESSAGE_MAX + 1];
};

/* 4. Khai báo hàm để các phần bên dưới có thể gọi lẫn nhau. */
int line_feed(struct line_reader *reader, const char *data, size_t length, line_callback callback,
    void *context);
int queue_line(struct out_queue *queue, const char *line);
int parse_port(const char *text, unsigned short *port);
int set_nonblocking(int fd);
int flush_queue(int fd, struct out_queue *queue);
static void stop_server(int signo);
static void remove_client(struct client *client);
static int handle_line(const char *line, void *context);
static struct client *add_client(int fd);
static void accept_client(int listener);
static int handle_ping(struct client *client);
static int handle_echo(struct client *client, const char *text);
static int handle_quit(struct client *client);
static struct client *find_name(const char *name);
static int handle_join(struct client *client, const char *name);
static int handle_who(struct client *client);
static int handle_private_message(struct client *client, const char *arguments);
static void notify_user_left(struct client *client);
int reply(struct client *client, const char *format, ...);
char *next_token(char **cursor);
int no_more(char *cursor);
int user_id(const char *name);
struct client *online(int id);
static int valid_name(const char *name);
static int valid_password(const char *text);
void app_disconnect(struct client *client);
static int account_command(struct client *client, const char *command, char *args);
static int friendship_command(struct client *client, const char *command, char *args);
int friends(int first, int second);
static void presence(struct client *client, const char *state);
int direct_command(struct client *client, const char *command, char *args);
static int handle_account_line(const char *line, struct client *client);
int audit_init(void);
void audit_close(void);
void audit(const char *event, const struct client *client);
int app_init(const char *path);
void app_close(void);
time_t monotonic_seconds(void);
int setting_seconds(const char *name, int fallback);
static int close_idle_client(struct client *client, time_t now, int idle, int guest);
static int record_auth_failure(struct client *client, const char *event);
static int queue_client_line(struct client *client, const char *line);
static int close_stalled_client(struct client *client, time_t now, int limit);
static int change_account_password(struct client *client, const char *old_password, const char *new_password);
static struct chat_group *find_group(const char *name);
static int group_size(const struct chat_group *group);
static int group_broadcast(struct chat_group *group, int except, const char *event);
static int create_group(struct client *client, const char *name);
static int invite_group_member(struct client *client, struct chat_group *group, int target);
static int join_invited_group(struct client *client, struct chat_group *group, int reject);
static int kick_group_member(struct client *client, struct chat_group *group, int target);
static int leave_group(struct client *client, struct chat_group *group);
static int send_group_message(struct client *client, struct chat_group *group, const char *body);
static int list_my_groups(struct client *client);
static int list_group_members(struct client *client, struct chat_group *group);
static int group_command(struct client *client, const char *command, char *args);
static int pending_message_count(int recipient);
static int parse_message_id(const char *text, unsigned long *id);
static int enqueue_offline_message(struct client *sender, int recipient, const char *body);
static struct offline_message *next_pending_message(int recipient, unsigned long after);
static void pump_offline_messages(struct client *client);
static int acknowledge_offline_message(struct client *client, unsigned long id);
static void purge_offline_pair(int first, int second);
static int offline_command(struct client *client, const char *command, char *args);
int main(int argc, char **argv);

/* 5. Biến dùng chung của chương trình. */
/* Dùng vùng nhớ tĩnh để tránh mảng lớn trên ngăn xếp; một vòng lặp quản lý toàn bộ trạng thái. */
static struct client clients[MAX_CLIENTS];

static struct account users[MAX_USERS + 1];
static int total_users;
static unsigned char requests[MAX_USERS + 1][MAX_USERS + 1];
static unsigned char friend_table[MAX_USERS + 1][MAX_USERS + 1];

static struct chat_group groups[MAX_GROUPS];

static struct offline_message mailbox[MAX_OFFLINE_MESSAGES];
static unsigned long next_offline_id = 1;

static FILE *log_file;
static volatile sig_atomic_t stopping;

/* 6. Cài đặt các hàm xử lý. */

/* Phần offline vẫn dùng struct/mảng và lệnh text theo mục 4.3 lecture note. */
static int pending_message_count(int recipient)
{
    int count = 0;
    for (int i = 0; i < MAX_OFFLINE_MESSAGES; ++i)
        if (mailbox[i].id && mailbox[i].recipient == recipient)
            ++count;
    return count;
}

static int parse_message_id(const char *text, unsigned long *id)
{
    if (!text || !*text)
        return -1;
    for (const char *p = text; *p; ++p)
        if (*p < '0' || *p > '9')
            return -1;
    errno = 0;
    unsigned long value = strtoul(text, NULL, 10);
    if (errno || !value)
        return -1;
    *id = value;
    return 0;
}

static int enqueue_offline_message(struct client *sender, int recipient, const char *body)
{
    if (pending_message_count(recipient) >= OFFLINE_PER_USER || !next_offline_id)
        return reply(sender, "507 OFFLINE MAILBOX FULL");
    for (int i = 0; i < MAX_OFFLINE_MESSAGES; ++i) {
        struct offline_message *message = &mailbox[i];
        if (message->id)
            continue;
        message->id = next_offline_id++;
        message->sender = sender->user_id;
        message->recipient = recipient;
        strcpy(message->body, body); /* direct_command đã kiểm tra tối đa 1000 byte. */
        audit("OFFLINE_QUEUED", sender);
        return reply(sender, "100 QUEUED %lu", message->id);
    }
    return reply(sender, "507 OFFLINE STORAGE FULL");
}

/* Tìm theo id, không theo vị trí mảng: ô trống có thể được dùng lại cho tin mới. */
static struct offline_message *next_pending_message(int recipient, unsigned long after)
{
    struct offline_message *first = NULL;
    for (int i = 0; i < MAX_OFFLINE_MESSAGES; ++i) {
        struct offline_message *message = &mailbox[i];
        if (message->id && message->recipient == recipient && message->id > after &&
            (!first || message->id < first->id))
            first = message;
    }
    return first;
}

/* Mỗi vòng select chỉ bổ sung tối đa 8 tin, không làm đầy hàng đợi gửi.
 * Chưa có ACK thì vẫn giữ tin; phiên LOGIN sau bắt đầu lại từ cursor = 0. */
static void pump_offline_messages(struct client *client)
{
    if (!client->user_id || client->closing || client->failed)
        return;
    for (int batch = 0; batch < 8; ++batch) {
        struct offline_message *message = next_pending_message(client->user_id, client->offline_cursor);
        if (!message)
            break;
        char line[MESSAGE_MAX + 128];
        int length = snprintf(line, sizeof(line), "EVENT OFFLINE_MSG %lu %s %s", message->id,
                              users[message->sender].name, message->body);
        if (length < 0 || (size_t)length + 2 > OUT_CAPACITY - client->output.used)
            break;
        if (reply(client, "%s", line) < 0)
            break;
        client->offline_cursor = message->id;
        audit("OFFLINE_DELIVERY", client);
    }
}

static int acknowledge_offline_message(struct client *client, unsigned long id)
{
    for (int i = 0; i < MAX_OFFLINE_MESSAGES; ++i) {
        if (mailbox[i].id != id)
            continue;
        if (mailbox[i].recipient != client->user_id)
            return reply(client, "403 MESSAGE OWNER REQUIRED");
        memset(&mailbox[i], 0, sizeof(mailbox[i]));
        audit("OFFLINE_ACK", client);
        break;
    }
    /* ACK lặp của tin đã xóa vẫn thành công, thuận tiện khi mạng ngắt giữa phản hồi. */
    return reply(client, "100 ACK %lu", id);
}

/* Hủy bạn thì xóa các tin chờ giữa hai người, tránh giao sau khi quyền bị thu hồi. */
static void purge_offline_pair(int first, int second)
{
    for (int i = 0; i < MAX_OFFLINE_MESSAGES; ++i)
        if (mailbox[i].id &&
            ((mailbox[i].sender == first && mailbox[i].recipient == second) ||
             (mailbox[i].sender == second && mailbox[i].recipient == first)))
            memset(&mailbox[i], 0, sizeof(mailbox[i]));
}

static int offline_command(struct client *client, const char *command, char *args)
{
    if (strcmp(command, "INBOX") && strcmp(command, "FETCH") && strcmp(command, "ACK"))
        return 2;
    if (!client->user_id)
        return reply(client, "401 LOGIN REQUIRED");
    if (!strcmp(command, "ACK")) {
        char *text = next_token(&args);
        unsigned long id;
        if (!text || !no_more(args) || parse_message_id(text, &id) < 0)
            return reply(client, "400 INVALID MESSAGE ID");
        return acknowledge_offline_message(client, id);
    }
    if (!no_more(args))
        return reply(client, "400 SYNTAX");
    if (!strcmp(command, "FETCH")) {
        client->offline_cursor = 0;
        return reply(client, "100 FETCH PENDING %d", pending_message_count(client->user_id));
    }
    return reply(client, "100 INBOX %d", pending_message_count(client->user_id));
}


/* Các lệnh nhóm là giao thức text tự định nghĩa theo mục 4.3 của lecture note. */
static struct chat_group *find_group(const char *name)
{
    for (int i = 0; i < MAX_GROUPS; ++i)
        if (groups[i].name[0] && !strcmp(groups[i].name, name))
            return &groups[i];
    return NULL;
}

/* Đếm bằng mảng để tránh phải đồng bộ thêm biến đếm khi JOIN/KICK/LEAVE. */
static int group_size(const struct chat_group *group)
{
    int count = 0;
    for (int id = 1; id <= total_users; ++id)
        if (group->members[id])
            ++count;
    return count;
}

/* Xếp sự kiện cho các thành viên online, bỏ qua người tạo sự kiện.
 * reply() đánh dấu riêng client quá chậm; vòng select sẽ dọn kết nối đó. */
static int group_broadcast(struct chat_group *group, int except, const char *event)
{
    int delivered = 0;
    for (int id = 1; id <= total_users; ++id) {
        if (!group->members[id] || id == except)
            continue;
        struct client *peer = online(id);
        if (peer && reply(peer, "%s", event) == 0)
            ++delivered;
    }
    return delivered;
}

static int create_group(struct client *client, const char *name)
{
    if (!valid_name(name))
        return reply(client, "400 INVALID GROUP NAME");
    if (find_group(name))
        return reply(client, "409 GROUP EXISTS");
    for (int i = 0; i < MAX_GROUPS; ++i) {
        struct chat_group *group = &groups[i];
        if (group->name[0])
            continue;
        memset(group, 0, sizeof(*group));
        strcpy(group->name, name);
        group->owner = client->user_id;
        group->members[client->user_id] = 1;
        audit("GROUP_CREATED", client);
        return reply(client, "100 GROUP CREATED %s", name);
    }
    return reply(client, "507 GROUP LIMIT");
}

/* Chỉ chủ nhóm được mời; tài khoản được mời phải chủ động GJOIN hoặc GREJECT. */
static int invite_group_member(struct client *client, struct chat_group *group, int target)
{
    if (group->owner != client->user_id)
        return reply(client, "403 OWNER REQUIRED");
    if (group->members[target])
        return reply(client, "409 ALREADY MEMBER");
    if (group->invitations[target])
        return reply(client, "409 GROUP INVITATION EXISTS");
    if (group_size(group) >= MAX_GROUP_MEMBERS)
        return reply(client, "507 GROUP FULL");
    group->invitations[target] = 1;
    struct client *peer = online(target);
    if (peer)
        reply(peer, "EVENT GROUP_INVITED %s %s", group->name, client->username);
    audit("GROUP_INVITED", client);
    return reply(client, "100 GROUP INVITED");
}

static int join_invited_group(struct client *client, struct chat_group *group, int reject)
{
    int me = client->user_id;
    if (!group->invitations[me])
        return reply(client, "403 GROUP INVITATION REQUIRED");
    if (!reject && group_size(group) >= MAX_GROUP_MEMBERS)
        return reply(client, "507 GROUP FULL");
    group->invitations[me] = 0;
    if (reject) {
        audit("GROUP_REJECTED", client);
        return reply(client, "100 GROUP REJECTED");
    }
    group->members[me] = 1;
    char event[128];
    snprintf(event, sizeof(event), "EVENT GROUP_JOINED %s %s", group->name, client->username);
    group_broadcast(group, me, event);
    audit("GROUP_JOINED", client);
    return reply(client, "100 GROUP JOINED %s", group->name);
}

static int kick_group_member(struct client *client, struct chat_group *group, int target)
{
    if (group->owner != client->user_id)
        return reply(client, "403 OWNER REQUIRED");
    if (!group->members[target])
        return reply(client, "404 NOT GROUP MEMBER");
    if (target == group->owner)
        return reply(client, "403 OWNER MUST LEAVE");
    char event[128];
    snprintf(event, sizeof(event), "EVENT GROUP_KICKED %s %s", group->name, users[target].name);
    group->members[target] = 0;
    group->invitations[target] = 0;
    struct client *peer = online(target);
    if (peer)
        reply(peer, "%s", event);
    group_broadcast(group, client->user_id, event);
    audit("GROUP_KICKED", client);
    return reply(client, "100 GROUP KICKED");
}

/* Chủ rời: chuyển quyền cho thành viên có mã nhỏ nhất. Nhóm rỗng được giải phóng. */
static int leave_group(struct client *client, struct chat_group *group)
{
    int me = client->user_id;
    if (!group->members[me])
        return reply(client, "403 GROUP MEMBER REQUIRED");
    char event[128];
    snprintf(event, sizeof(event), "EVENT GROUP_LEFT %s %s", group->name, client->username);
    group->members[me] = 0;
    group_broadcast(group, me, event);
    if (!group_size(group)) {
        memset(group, 0, sizeof(*group));
    } else if (group->owner == me) {
        for (int id = 1; id <= total_users; ++id)
            if (group->members[id]) {
                group->owner = id;
                snprintf(event, sizeof(event), "EVENT GROUP_OWNER %s %s", group->name, users[id].name);
                group_broadcast(group, 0, event);
                break;
            }
    }
    audit("GROUP_LEFT", client);
    return reply(client, "100 GROUP LEFT");
}

static int send_group_message(struct client *client, struct chat_group *group, const char *body)
{
    if (!group->members[client->user_id])
        return reply(client, "403 GROUP MEMBER REQUIRED");
    if (!*body || strlen(body) > MESSAGE_MAX)
        return reply(client, "400 MESSAGE LENGTH");
    char event[MESSAGE_MAX + 100];
    snprintf(event, sizeof(event), "EVENT GROUP_MSG %s %s %s", group->name, client->username, body);
    int delivered = group_broadcast(group, client->user_id, event);
    audit("GROUP_MESSAGE", client);
    /* Chỉ xác nhận số hàng đợi online nhận tin; không lưu tin cho thành viên offline. */
    return reply(client, "100 GROUP SENT %d", delivered);
}

/* Danh sách chỉ lộ nhóm mà người dùng là thành viên hoặc có lời mời. */
static int list_my_groups(struct client *client)
{
    int me = client->user_id;
    for (int i = 0; i < MAX_GROUPS; ++i) {
        struct chat_group *group = &groups[i];
        if (!group->name[0])
            continue;
        if (group->members[me]) {
            if (reply(client, "ITEM GROUP %s %s %d", group->name,
                      group->owner == me ? "OWNER" : "MEMBER", group_size(group)) < 0)
                return -1;
        } else if (group->invitations[me]) {
            if (reply(client, "ITEM GROUP_INVITE %s %s", group->name, users[group->owner].name) < 0)
                return -1;
        }
    }
    return reply(client, "100 END");
}

static int list_group_members(struct client *client, struct chat_group *group)
{
    if (!group->members[client->user_id])
        return reply(client, "403 GROUP MEMBER REQUIRED");
    for (int id = 1; id <= total_users; ++id)
        if (group->members[id])
            if (reply(client, "ITEM MEMBER %s %s %s", users[id].name,
                      group->owner == id ? "OWNER" : "MEMBER", online(id) ? "ONLINE" : "OFFLINE") < 0)
                return -1;
    return reply(client, "100 END");
}

/* Bộ phân phối kiểm tra phiên và cú pháp; từng hàm phía trên kiểm tra quyền cụ thể. */
static int group_command(struct client *client, const char *command, char *args)
{
    if (strcmp(command, "GCREATE") && strcmp(command, "GROUPS") && strcmp(command, "GMEMBERS") && strcmp(command, "GINVITE") && strcmp(command, "GJOIN") && strcmp(command, "GREJECT") && strcmp(command, "GKICK") && strcmp(command, "GLEAVE") && strcmp(command, "GMSG"))
        return 2;
    if (!client->user_id)
        return reply(client, "401 LOGIN REQUIRED");
    if (!strcmp(command, "GROUPS"))
        return no_more(args) ? list_my_groups(client) : reply(client, "400 SYNTAX");
    char *name = next_token(&args);
    int targeted = !strcmp(command, "GINVITE") || !strcmp(command, "GKICK");
    char *target_name = targeted ? next_token(&args) : NULL;
    while (*args == ' ')
        ++args;
    if (!name || (targeted && !target_name) || (strcmp(command, "GMSG") && !no_more(args)))
        return reply(client, "400 SYNTAX");
    if (!strcmp(command, "GCREATE"))
        return create_group(client, name);
    struct chat_group *group = find_group(name);
    if (!group)
        return reply(client, "404 NO GROUP");
    if (!strcmp(command, "GMEMBERS"))
        return list_group_members(client, group);
    if (!strcmp(command, "GJOIN") || !strcmp(command, "GREJECT"))
        return join_invited_group(client, group, !strcmp(command, "GREJECT"));
    if (!strcmp(command, "GLEAVE"))
        return leave_group(client, group);
    if (!strcmp(command, "GMSG"))
        return send_group_message(client, group, args);
    int target = user_id(target_name);
    if (!target)
        return reply(client, "404 NO USER");
    return !strcmp(command, "GINVITE") ? invite_group_member(client, group, target) :
                                         kick_group_member(client, group, target);
}

/* Đổi mật khẩu có xác thực, giới hạn thử sai và reset bộ đếm khi thành công. */
static int change_account_password(struct client *client, const char *old_password, const char *new_password)
{
    if (!client->user_id)
        return reply(client, "401 LOGIN REQUIRED");
    if (!valid_password(new_password))
        return reply(client, "400 PASSWORD LENGTH 8..128");
    if (strcmp(users[client->user_id].password, old_password))
        return record_auth_failure(client, "PASSWORD_CHANGE_FAILED");
    client->login_failures = 0;
    strcpy(users[client->user_id].password, new_password);
    audit("PASSWORD_CHANGED", client);
    return reply(client, "100 PASSWORD CHANGED");
}

/* Client không đọc dữ liệu không được giữ socket và hàng đợi vô hạn. */
static int close_stalled_client(struct client *client, time_t now, int limit)
{
    if (!client->output.used || now - client->write_progress < limit)
        return 0;
    audit("WRITE_TIMEOUT", client);
    remove_client(client);
    return 1;
}

/* Ghi mốc chờ cho cả phản hồi của các lệnh JOIN/WHO/PMSG tuần 3. */
static int queue_client_line(struct client *client, const char *line)
{
    if (client->output.used == 0)
        client->write_progress = monotonic_seconds();
    return queue_line(&client->output, line);
}

/* Đếm lần thử sai và ngừng nhận lệnh khi chạm giới hạn, vẫn gửi hết phản hồi. */
static int record_auth_failure(struct client *client, const char *event)
{
    audit(event, client);
    ++client->login_failures;
    if (client->login_failures >= 5)
        client->closing = 1;
    return reply(client, "403 BAD CREDENTIALS");
}

/* Đóng riêng kết nối quá hạn, chọn giới hạn theo trạng thái đăng nhập. */
static int close_idle_client(struct client *client, time_t now, int idle, int guest)
{
    int limit = client->user_id ? idle : guest;
    if (now - client->last_activity < limit)
        return 0;
    audit("IDLE_TIMEOUT", client);
    remove_client(client);
    return 1;
}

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

time_t monotonic_seconds(void)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) < 0)
        return 0;
    return now.tv_sec;
}

/* Ghi sự kiện và quản lý vòng đời tài khoản RAM/log. */
void app_close(void)
{
    memset(users, 0, sizeof(users));
    memset(groups, 0, sizeof(groups));
    memset(mailbox, 0, sizeof(mailbox));
    next_offline_id = 1;
    audit("SERVER_STOP", NULL);
    audit_close();
}

/* Ghi sự kiện và quản lý vòng đời tài khoản RAM/log. */
int app_init(const char *path)
{
    (void)path;
    if (audit_init() < 0)
        return -1;
    total_users = 0;
    memset(users, 0, sizeof(users));
    memset(groups, 0, sizeof(groups));
    memset(mailbox, 0, sizeof(mailbox));
    next_offline_id = 1;
    memset(friend_table, 0, sizeof(friend_table));
    memset(requests, 0, sizeof(requests));
    audit("SERVER_START", NULL);
    return 0;
}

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

void audit_close(void)
{
    if (log_file)
        fclose(log_file);
    log_file = NULL;
}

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

/* Thử các lệnh tài khoản trước, giữ bộ lệnh JOIN/WHO/PMSG cho chế độ tạm tuần 3. */
static int handle_account_line(const char *line, struct client *client)
{
    char copy[LINE_MAX_BYTES + 1];
    strcpy(copy, line);
    char *args = copy;
    char *command = next_token(&args);
    if (!command)
        return 2; /* Chưa xử lý: chuyển tiếp cho bộ lệnh tuần 3. */
    int result = offline_command(client, command, args);
    if (result != 2)
        return result;
    result = group_command(client, command, args);
    if (result != 2)
        return result;
    result = account_command(client, command, args);
    if (result != 2)
        return result;
    if (!strcmp(command, "ADD") || !strcmp(command, "REQUESTS") || !strcmp(command, "ACCEPT") || !strcmp(command, "REJECT") || !strcmp(command, "UNFRIEND") || !strcmp(command, "FRIENDS")) {
        if (!client->user_id)
            return reply(client, "401 LOGIN REQUIRED");
        return friendship_command(client, command, args);
    }
    if (!strcmp(command, "MSG") || !strcmp(command, "ENDCHAT") ||
        (client->user_id && !strcmp(command, "PMSG"))) {
        if (!client->user_id)
            return reply(client, "401 LOGIN REQUIRED");
        return direct_command(client, !strcmp(command, "PMSG") ? "MSG" : command, args);
    }
    if (client->user_id && (!strcmp(command, "JOIN") || !strcmp(command, "PMSG")))
        return reply(client, "409 USE ACCOUNT COMMANDS");
    return 2;
}

/* Chỉ chuyển tin giữa các tài khoản là bạn bè và đang online. */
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
    if (!peer) {
        if (ending)
            return reply(client, "409 USER OFFLINE");
        return enqueue_offline_message(client, target, args);
    }
    int result = ending ? reply(peer, "EVENT CHAT_ENDED %s", client->username) :
                          reply(peer, "EVENT DM %s %s", client->username, args);
    if (result < 0)
        return reply(client, "503 RECIPIENT TOO SLOW");

    /* SENT chỉ xác nhận server đã xếp tin vào hàng đợi, chưa chứng minh người nhận đã nhận hoặc đọc. */
    audit(ending ? "CHAT_ENDED" : "DIRECT_MESSAGE", client);
    return reply(client, ending ? "100 CHAT ENDED" : "100 SENT");
}

static void presence(struct client *client, const char *state)
{
    for (int id = 1; id <= total_users; ++id)
        if (friends(client->user_id, id)) {
            struct client *peer = online(id);
            if (peer) reply(peer, "EVENT %s %s", state, client->username);
        }
}

int friends(int first, int second)
{
    return first > 0 && first <= total_users && second > 0 && second <= total_users && friend_table[first][second];
}

/* Quản lý lời mời và quan hệ bạn bè theo mã tài khoản. */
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
        purge_offline_pair(me, target);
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

/* Xử lý tài khoản, kiểm tra tham số và quyền theo phiên đăng nhập. */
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
    if (!strcmp(command, "PASSWD"))
        return change_account_password(client, first, second);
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
    if (!id || strcmp(users[id].password, second))
        return record_auth_failure(client, "LOGIN_FAILED");
    client->login_failures = 0;
    if (online(id))
        return reply(client, "409 ACCOUNT ONLINE");
    /* Rời định danh JOIN tạm trước khi dùng danh tính tài khoản đã xác thực. */
    if (client->nickname[0]) {
        notify_user_left(client);
        client->nickname[0] = '\0';
    }
    client->offline_cursor = 0;
    client->user_id = id;
    strcpy(client->username, first);
    reply(client, "100 LOGGED IN %s", first);
    presence(client, "ONLINE");
    audit("LOGIN", client);

    return 0;
}

/* Giải phóng phiên tài khoản; từ mốc 04 thông báo OFFLINE cho bạn bè. */
void app_disconnect(struct client *client)
{
    if (client->user_id) {
        presence(client, "OFFLINE");
        audit("LOGOUT", client);

        client->user_id = 0;
        client->username[0] = '\0';
    }
}

static int valid_password(const char *text)
{
    return text && strlen(text) >= 8 && strlen(text) <= 128;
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

struct client *online(int id)
{
    for (int i = 0; i < MAX_CLIENTS; ++i)
        if (clients[i].fd >= 0 && !clients[i].closing && !clients[i].failed && clients[i].user_id == id)
            return &clients[i];
    return NULL;
}

int user_id(const char *name)
{
    if (name)
        for (int id = 1; id <= total_users; ++id)
            if (!strcmp(users[id].name, name))
                return id;
    return 0;
}

int no_more(char *cursor)
{
    while (*cursor == ' ')
        ++cursor;
    return !*cursor;
}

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

/* Báo cho các kết nối còn hoạt động khi một nickname rời đi. */
static void notify_user_left(struct client *client)
{
    /* Server chủ động báo nickname đã rời để client cập nhật giao diện. */
    if (client->nickname[0]) {
        char event[80];
        snprintf(event, sizeof(event), "EVENT LEFT %s", client->nickname);
        for (int i = 0; i < MAX_CLIENTS; ++i)
            if (&clients[i] != client && clients[i].fd >= 0 && !clients[i].closing && clients[i].nickname[0])
                queue_client_line(&clients[i], event);
    }
}

/* Tách người nhận và nội dung, kiểm tra rồi xếp tin vào hàng đợi người nhận. */
static int handle_private_message(struct client *client, const char *arguments)
{
    char copy[LINE_MAX_BYTES + 1];
    strcpy(copy, arguments);
    char *body = strchr(copy, ' ');
    if (!body)
        return queue_client_line(client, "400 SYNTAX");
    *body++ = '\0';
    if (!*body || strlen(body) > 1000)
        return queue_client_line(client, "400 MESSAGE LENGTH");
    struct client *recipient = find_name(copy);
    if (!recipient)
        return queue_client_line(client, "404 NO USER");
    char response[1100];
    snprintf(response, sizeof(response), "EVENT PMSG %s %s", client->nickname, body);
    if (queue_client_line(recipient, response) < 0)
        return queue_client_line(client, "503 RECIPIENT TOO SLOW");
    return queue_client_line(client, "100 SENT");

}

/* Liệt kê các kết nối đã JOIN, kết thúc danh sách bằng 100 END. */
static int handle_who(struct client *client)
{
    char response[64];
    for (int i = 0; i < MAX_CLIENTS; ++i)
        if (clients[i].fd >= 0 && !clients[i].closing && clients[i].nickname[0]) {
            snprintf(response, sizeof(response), "ITEM USER %s", clients[i].nickname);
            if (queue_client_line(client, response) < 0)
                return -1;
        }
    return queue_client_line(client, "100 END");

}

/* Kiểm tra nickname và gắn tên tạm cho kết nối hiện tại. */
static int handle_join(struct client *client, const char *name)
{
    size_t length = strlen(name);
    if (length < 3 || length > 24)
        return queue_client_line(client, "400 INVALID NICKNAME");
    for (const char *p = name; *p; ++p)
        if (!((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '_'))
            return queue_client_line(client, "400 INVALID NICKNAME");
    if (client->nickname[0] || find_name(name))
        return queue_client_line(client, "409 NAME IN USE");
    strcpy(client->nickname, name);
    return queue_client_line(client, "100 JOINED");
}

static struct client *find_name(const char *name)
{
    for (int i = 0; i < MAX_CLIENTS; ++i)
        if (clients[i].fd >= 0 && !clients[i].closing && strcmp(clients[i].nickname, name) == 0)
            return &clients[i];
    return NULL;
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

/* Hàm xử lý tín hiệu chỉ đặt cờ; vòng lặp chính sẽ đóng socket và dọn tài nguyên. */
static void stop_server(int signo)
{
    (void)signo;
    stopping = 1;
}

/* Thông báo trạng thái nếu có phiên đăng nhập, đóng socket và trả ô về trạng thái trống. */
static void remove_client(struct client *client)
{
    audit("DISCONNECT", client);
    app_disconnect(client);
    notify_user_left(client);
    fprintf(stderr, "Disconnected fd=%d\n", client->fd);
    close(client->fd);
    memset(client, 0, sizeof(*client));
    client->fd = -1;
}

/* Xử lý lệnh PING/QUIT của tuần 1 và báo lỗi cho lệnh chưa hỗ trợ. */
/* Trả lời kiểm tra kết nối qua hàng đợi, không send trực tiếp trong callback. */
static int handle_ping(struct client *client)
{
    return queue_client_line(client, "100 PONG");
}

/* Chỉ nhận nội dung sau tiền tố ECHO; dữ liệu vẫn qua kiểm tra giới hạn hàng đợi. */
static int handle_echo(struct client *client, const char *text)
{
    if (*text == '\0')
        return queue_client_line(client, "400 EMPTY ECHO");
    return queue_client_line(client, text);
}

/* Xếp BYE trước khi đánh dấu đóng; dừng parser để bỏ lệnh nằm sau QUIT. */
static int handle_quit(struct client *client)
{
    if (queue_client_line(client, "100 BYE") < 0)
        return -1;
    app_disconnect(client);
    client->closing = 1;
    return 1;
}

static int handle_line(const char *line, void *context)
{
    struct client *client = context;
    if (client->closing)
        return 1;
    for (const unsigned char *p = (const unsigned char *)line; *p; ++p)
        if (*p < 32 || *p == 127)
            return reply(client, "400 CONTROL CHARACTER");
    int account_result = handle_account_line(line, client);
    if (account_result != 2)
        return account_result;
    if (strcmp(line, "PING") == 0)
        return handle_ping(client);
    if (strcmp(line, "QUIT") == 0) {
        return handle_quit(client);
    }
    if (strncmp(line, "ECHO ", 5) == 0)
        return handle_echo(client, line + 5);
    if (strncmp(line, "JOIN ", 5) == 0)
        return handle_join(client, line + 5);
    if (!*line)
        return queue_client_line(client, "400 UNKNOWN COMMAND");
    if (!client->nickname[0] && (!strcmp(line, "WHO") || !strncmp(line, "PMSG ", 5)))
        return queue_client_line(client, "401 JOIN REQUIRED");
    if (strcmp(line, "WHO") == 0)
        return handle_who(client);
    if (strncmp(line, "PMSG ", 5) == 0)
        return handle_private_message(client, line + 5);
    return queue_client_line(client, "400 UNKNOWN COMMAND");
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
        fd_set reads, writes;
        FD_ZERO(&reads);
        FD_ZERO(&writes);
        FD_SET(listener, &reads);
        int maxfd = listener;
        for (size_t i = 0; i < MAX_CLIENTS; ++i) {
            struct client *client = &clients[i];
            if (client->fd < 0)
                continue;
            if (close_idle_client(client, monotonic_seconds(), idle_seconds, guest_seconds))
                continue;
            if (close_stalled_client(client, monotonic_seconds(), write_seconds))
                continue;
            if (client->failed) {
                remove_client(client);
                continue;
            }
            pump_offline_messages(client);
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
            if (client->failed) {
                remove_client(client);
                continue;
            }
            if (FD_ISSET(client->fd, &reads)) {
                char buffer[2048];
                ssize_t count = recv(client->fd, buffer, sizeof(buffer), 0);
                if (count > 0) {
                    client->last_activity = monotonic_seconds();
                    if (line_feed(&client->input, buffer, (size_t)count,
                                  handle_line, client) < 0) {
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
            if (client->output.used < before_write || !client->output.used)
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
