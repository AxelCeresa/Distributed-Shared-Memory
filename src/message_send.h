#ifndef __MESSAGE_SEND_H__
#define __MESSAGE_SEND_H__


/* CONNEXION messages */
int send_initialisation(int fd, char instruction);
int send_req_connection(int fd);
int send_rep_connection(int fd);

/* MUTEX messages */
int send_req_mutex(int fd);
int send_rep_mutex(int fd);

/* PAGES messages */
int send_req_page(int fd, int id_page);
int send_rep_page(int fd, int id_page);
int send_invalidate(int fd, int id_page);

/* CONTROL messages */
int send_wait(int fd);
int send_end(int fd);
int send_panic();


#endif
