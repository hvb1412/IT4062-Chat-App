#ifndef APP_H
#define APP_H

#include "stream.h"
#include <time.h>

#define MAX_CLIENTS 64
#define USERNAME_MAX 24
#define MESSAGE_MAX 1000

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

extern struct client clients[MAX_CLIENTS];

int app_init(const char *path);
void app_close(void);
int app_handle(const char *line, void *context);
void app_disconnect(struct client *client);
void app_tick(void);
int reply(struct client *client, const char *format, ...);
int user_id(const char *name);
int friends(int a, int b);
struct client *online(int id);
char *next_token(char **cursor);
int no_more(char *cursor);
int direct_command(struct client *client, const char *command, char *args);
time_t monotonic_seconds(void);
int setting_seconds(const char *name, int fallback);
int audit_init(void);
void audit_close(void);
void audit(const char *event, const struct client *client);

#endif
