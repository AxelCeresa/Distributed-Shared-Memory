#ifndef __MESSAGE_RECEIVE_H__
#define __MESSAGE_RECEIVE_H__


#include "stdint.h"

/* NETWORK messages */
int recv_req_connection(int fd);
int recv_rep_connection(int fd);
/* MUTEX messages */
int recv_req_mutex(int fd, uint64_t previous_clock, uint64_t received_clock);
int recv_rep_mutex(int fd);
/* PAGES messages */
int recv_req_page(int fd);
int recv_rep_page(int fd);
int recv_invalidate(int fd);
/* CONTROL messages */
int recv_end(int fd);


#endif
