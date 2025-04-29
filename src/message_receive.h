#ifndef __MESSAGE_RECEIVE_H__
#define __MESSAGE_RECEIVE_H__


#include <stdint.h>

/* NETWORK messages */
int recv_initialisation(int fd, unsigned short *port, char *instruction);
int recv_req_connection(int fd);
int recv_rep_connection(int fd);
int recv_req_connection_owners(int fd);
int recv_rep_connection_owners(int fd);
/* MUTEX messages */
int recv_req_mutex(int fd, uint64_t request_clock);
int recv_rep_mutex(int fd);
/* PAGES messages */
int recv_req_page(int fd);
int recv_rep_page(int fd);
int recv_invalidate(int fd);
/* CONTROL messages */
int recv_wait(int fd);
int recv_end(int fd);


#endif
