#ifndef __NETWORK_H__
#define __NETWORK_H__

#include "dsm_data.h"

#define MAX_WAITING MAX_USER

size_t full_read(int fd, void *buf, size_t count);
size_t full_write(int fd, void *buf, size_t count);

int init_accept_socket(int port);
int init_communication_socket(u_long ip_addr, u_short port);


#endif
