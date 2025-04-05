#ifndef __MESSAGE_SEND_H__
#define __MESSAGE_SEND_H__


#include <netinet/in.h>
#include <sys/types.h>
#include <stdint.h>



// Application's messages
int send_req_connection(u_long ip_addr, u_short port);
int send_rep_connection(int fd);
int send_req_mutex(uint8_t mode, uint64_t offset, uint64_t size);
int send_rep_mutex(int fd);
int send_req_page(int fd, int id_page);
int send_rep_page(int fd, int id_page, char* page);
int send_invalidate(int id_page);
int send_end(int* id_pages, char** pages);

// Control's message
int send_thread_poll(int fd);
int send_panic(int fd_banned);


#endif