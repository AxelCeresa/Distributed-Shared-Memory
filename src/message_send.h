#ifndef __MESSAGE_SEND_H__
#define __MESSAGE_SEND_H__


#include <netinet/in.h>
#include <sys/types.h>
#include <stdint.h>


/* NETWORK messages */
int send_req_connection(u_long ip_addr, u_short port);
int send_rep_connection(int fd);
/* MUTEX messages */
int send_req_mutex();
int send_rep_mutex(int fd);
/* PAGES messages */
int send_req_page(int fd, int id_page);
int send_rep_page(int fd, int id_page, char* page);
int send_invalidate(int id_page);
/* CONTROL messages */
int send_end(int* id_pages, char** pages);
int send_thread_poll(int fd);
int send_panic(int fd_banned);


#endif
