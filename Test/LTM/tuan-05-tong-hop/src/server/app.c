#include "app.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define MAX_USERS 100
/* Mô hình học tập: tài khoản và mật khẩu giả chỉ lưu trong RAM, không ghi ra đĩa. */
struct account { char name[25]; char password[129]; };
static struct account users[MAX_USERS + 1];
static int total_users;
static unsigned char friend_table[MAX_USERS + 1][MAX_USERS + 1];
static unsigned char requests[MAX_USERS + 1][MAX_USERS + 1];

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
        if (strcmp(users[client->user_id].password, first))
            return reply(client, "403 BAD CREDENTIALS");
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
