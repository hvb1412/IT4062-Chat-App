#ifndef UNIT_IN_PRODUCT
#include "stream.h"
#endif

#include <assert.h>
#include <stdio.h>
#include <string.h>

struct capture {
    char lines[4][LINE_MAX_BYTES + 1];
    size_t count;
};

static int capture_line(const char *line, void *context)
{
    struct capture *capture = context;
    assert(capture->count < 4);
    strcpy(capture->lines[capture->count++], line);
    return 0;
}

int main(void)
{
    const char *wire = "PING\r\nQUIT\r\n";
    size_t length = strlen(wire);
    /* Thử mọi vị trí chia dữ liệu thành hai phần, kể cả vị trí giữa CR và LF. */
    for (size_t split = 0; split <= length; ++split) {
        struct line_reader reader = {0};
        struct capture capture = {0};
        assert(line_feed(&reader, wire, split, capture_line, &capture) == 0);
        assert(line_feed(&reader, wire + split, length - split,
                         capture_line, &capture) == 0);
        assert(capture.count == 2 && reader.used == 0);
        assert(strcmp(capture.lines[0], "PING") == 0);
        assert(strcmp(capture.lines[1], "QUIT") == 0);
    }
    struct line_reader reader = {0};
    struct capture capture = {0};
    char maximum[LINE_MAX_BYTES + 2];
    memset(maximum, 'x', LINE_MAX_BYTES);
    memcpy(maximum + LINE_MAX_BYTES, "\r\n", 2);
    assert(line_feed(&reader, maximum, sizeof(maximum), capture_line, &capture) == 0);
    assert(capture.count == 1 && strlen(capture.lines[0]) == LINE_MAX_BYTES);
    memset(&reader, 0, sizeof(reader));
    memset(maximum, 'x', sizeof(maximum));
    assert(line_feed(&reader, maximum, sizeof(maximum), capture_line, &capture) == -1);

    const char *invalid[] = {"PING\n", "PI\0NG\r\n", "PI\rNG\r\n"};
    const size_t sizes[] = {5, 8, 8};
    for (size_t i = 0; i < 3; ++i) {
        memset(&reader, 0, sizeof(reader));
        assert(line_feed(&reader, invalid[i], sizes[i], capture_line, &capture) == -1);
    }
    struct out_queue queue = {0};
    assert(queue_line(&queue, "PING") == 0);
    assert(queue.used == 6 && memcmp(queue.data, "PING\r\n", 6) == 0);
    assert(queue_line(&queue, "bad\r\nline") == -1);
    while (queue_line(&queue, "PING") == 0)
        ;
    assert(queue.used <= OUT_CAPACITY);
    puts("stream tests: passed (all split positions, bounds, invalid frames, queue)");
    return 0;
}
