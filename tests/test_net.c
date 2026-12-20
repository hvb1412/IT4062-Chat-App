#ifndef UNIT_IN_PRODUCT
#include "net.h"
#endif

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

int main(void)
{
    unsigned short port;
    assert(parse_port("5000", &port) == 0 && port == 5000);
    assert(parse_port("65535", &port) == 0 && port == 65535);
    const char *bad[] = {"", "0", "-1", "65536", " 80", "80x", "9999999999999999999999"};
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i)
        assert(parse_port(bad[i], &port) < 0);
    int sockets[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) == 0);
    int size = 1024;
    assert(setsockopt(sockets[0], SOL_SOCKET, SO_SNDBUF, &size, sizeof(size)) == 0);
    assert(set_nonblocking(sockets[0]) == 0 && set_nonblocking(sockets[1]) == 0);
    struct out_queue queue = {0};
    char line[1001];
    memset(line, 'a', 1000);
    line[1000] = '\0';
    for (int i = 0; i < 15; ++i)
        assert(queue_line(&queue, line) == 0);
    char expected[OUT_CAPACITY], received[OUT_CAPACITY];
    size_t total = queue.used, used = 0;
    memcpy(expected, queue.data, total);
    assert(flush_queue(sockets[0], &queue) == 0);
    assert(queue.used > 0 && queue.used < total); /* Xác nhận send() thực sự chỉ gửi được một phần dữ liệu. */
    for (int i = 0; used < total && i < 10000; ++i) {
        ssize_t n = recv(sockets[1], received + used, total - used, 0);
        if (n > 0)
            used += (size_t)n;
        else
            assert(n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK));
        assert(flush_queue(sockets[0], &queue) == 0);
    }
    assert(used == total && queue.used == 0 && memcmp(expected, received, total) == 0);
    close(sockets[1]);
    assert(queue_line(&queue, "PING") == 0);
    assert(flush_queue(sockets[0], &queue) < 0); /* Socket đã đóng phải trả lỗi, không làm tiến trình chết vì SIGPIPE. */
    close(sockets[0]);
    puts("net tests: passed (ports, real partial writes, EAGAIN, closed peer)");
    return 0;
}
