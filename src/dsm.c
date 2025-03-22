/* Library + handler & page management */
#include "dsm.h"
#include "network.h"
#include "message.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <poll.h>


/*********************************GLOBAL VARIABLES************************************/

static int SIZE_PAGE; // initialisation impossible statiquement

int my_id;
int my_fd;
unsigned long clock;
short state;
int* pageOwner;
int id_site[MAX_USER];
struct sockaddr_in addr_list[MAX_USER];
int nb_sites;



/************************************Thread Message*********************************/

// A definir
int recv_req_connection(int fd);
int recv_rep_connection(int fd);
int recv_new_site(int fd);
int recv_hello(int fd);
int recv_req_mutex(int fd);
int recv_rep_mutex(int fd);
int recv_req_page(int fd);
int recv_rep_page(int fd);
int recv_invalidate(int fd);
int recv_end(int fd);



void* thread_fn_message(void* arg){
	struct pollfd poll_list[MAX_USER];
	int retval, i;

	for (i = 0; i < nb_sites; i++){
		// Si on choisi de mettre -1 dans la case i (Voir message.c)
		if (id_site[i] != -1){
			poll_list[i].fd = id_site[i];
			poll_list[i].events = POLLIN;
		}
	}

	while(1){ // Gerer la fin ou le deblocage
		retval = poll(poll_list, nb_sites-1, -1);
		if (retval == -1){
			perror("poll");
			return NULL;
		}

		i = 0;
		while(retval > 0){
			if (poll_list[i].revents & POLLIN){
				int val;
				short message;

				val = full_read(id_site[i], &message, sizeof(short));
				if (val < 0) return NULL;

				switch(message){
					case REQ_CONNECTION:
						recv_req_connection(id_site[i]);
						break;
					case REP_CONNECTION:
						recv_rep_connection(id_site[i]);
						break;
					case NEW_SITE:
						recv_new_site(id_site[i]);
						break;
					case HELLO:
						recv_hello(id_site[i]);
						break;
					case REQ_MUTEX:
						recv_req_mutex(id_site[i]);
						break;
					case REP_MUTEX:
						recv_rep_mutex(id_site[i]);
						break;
					case REQ_PAGE:
						recv_req_page(id_site[i]);
						break;
					case REP_PAGE:
						recv_rep_page(id_site[i]);
						break;
					case INVALIDATE:
						recv_invalidate(id_site[i]);
						break;
					case END:
						recv_end(id_site[i]);
						break;
					default:
						return NULL;
				}
			}
			i++;
		}
	}
}



/**************************************DSM API**************************************/

void *init_dsm(size_t size){
	SIZE_PAGE = getpagesize();
	pageOwner = (int*) malloc(sizeof(int)*SIZE_PAGE);
	if (pageOwner == NULL) return NULL;

	// Suite
	return NULL; // pour enlever les warning
}


size_t *connect_dsm(struct sockaddr_in addr){
	SIZE_PAGE = getpagesize();
	pageOwner = (int*) malloc(sizeof(int)*SIZE_PAGE);
	if (pageOwner == NULL) return NULL;

	// Suite
	return NULL; // pour enlever les warning
}


