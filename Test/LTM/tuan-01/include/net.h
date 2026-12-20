#ifndef NET_H
#define NET_H
#include <stddef.h>

int parse_port(const char *text, unsigned short *port);
int send_all(int fd, const char *data, size_t length);
#endif
