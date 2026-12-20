#ifndef NET_H
#define NET_H

#include "stream.h"

int parse_port(const char *text, unsigned short *port);
int set_nonblocking(int fd);
/* Gửi phần dữ liệu có thể gửi ngay; giữ phần còn lại để gửi khi socket sẵn sàng ghi. */
int flush_queue(int fd, struct out_queue *queue);

#endif
