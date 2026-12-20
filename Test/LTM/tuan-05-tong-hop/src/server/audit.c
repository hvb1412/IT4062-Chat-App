#include "app.h"

#include <stdio.h>
#include <stdlib.h>
#include <errno.h>

static FILE *log_file;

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
