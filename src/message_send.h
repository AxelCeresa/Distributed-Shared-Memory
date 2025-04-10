#ifndef __MESSAGE_SEND_H__
#define __MESSAGE_SEND_H__


#include <netinet/in.h>
#include <sys/types.h>
#include <stdint.h>


/* NETWORK messages */
int send_req_connection(int fd);
int send_rep_connection(int fd);
int send_req_connection_owners(int fd);
int send_rep_connection_owners(int fd);
/* MUTEX messages */
int send_req_mutex(int fd);
int send_rep_mutex(int fd);
/* PAGES messages */
int send_req_page(int fd, int id_page);
int send_rep_page(int fd, int id_page);
int send_invalidate(int id_page);
/* CONTROL messages */
int send_end(int* id_pages, char** pages);
int send_panic();


#endif
