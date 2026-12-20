#ifndef STREAM_H
#define STREAM_H

#include <stddef.h>

/* Mỗi thông điệp có tối đa 4096 byte nội dung, kết thúc bằng CRLF (\r\n). */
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

/* Hàm xử lý dòng trả 0 để tiếp tục, 1 để dừng, -1 khi có lỗi.
 * Dòng có ký tự kết thúc NUL và chỉ được sử dụng trong lúc hàm đang chạy. */
typedef int (*line_callback)(const char *line, void *context);
int line_feed(struct line_reader *reader, const char *data, size_t length,
              line_callback callback, void *context);
int queue_line(struct out_queue *queue, const char *line);

#endif
