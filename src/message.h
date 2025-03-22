#ifndef __MESSAGE_H__
#define __MESSAGE_H__


#include <netinet/in.h>
#include <sys/types.h>


#define REQ_CONNECTION 1
#define NEW_SITE 2
#define REP_CONNECTION 3
#define HELLO 4
#define REQ_MUTEX 5
#define REP_MUTEX 6
#define REQ_PAGE 7
#define REP_PAGE 8
#define INVALIDATE 9
#define END 10


// A voir pour les parametres choisis
int send_req_connection(u_long ip_addr, u_short port);
int send_rep_connection(int fd, unsigned long size_dsm, struct sockaddr_in* ips, int* owners, int nb_sites, unsigned long clock);
int send_new_site(int * id_sites, int nb_sites, int id, unsigned long clock);
int send_hello(int fd, int id, unsigned long clock);
int send_req_mutex(int* id_sites, int nb_sites, short mode, unsigned long offset, unsigned long size, unsigned long clock);
int send_rep_mutex(int fd, unsigned long clock);
int send_req_page(int fd, int id_page, unsigned long clock);
int send_rep_page(int fd, int id_page, char* page, int size_page, unsigned long clock);
int send_invalidate(int* id_sites, int nb_sites, int id_page, unsigned long clock);
int send_end(int* id_sites, int nb_sites, int nb_pages, int* id_pages, char** pages, int size_page, unsigned long clock);


#endif