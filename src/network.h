#ifndef NETWORK_H
#define NETWORK_H

#define MAX_WAITING 10

size_t full_read(int fd, char *buf, size_t count);
size_t full_write(int fd, char *buf, size_t count);

int init_listen_socket();

#endif
