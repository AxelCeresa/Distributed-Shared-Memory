/* Library + handler & page management */
#include "dsm.h"
#include "network.h"
#include "message.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <poll.h>
#include <pthread.h>
#include <sys/mman.h>
#include <stdbool.h>
#include <signal.h>

/*********************************GLOBAL VARIABLES************************************/

static int SIZE_PAGE; // initialisation impossible statiquement

int my_id;
int my_fd;
unsigned long clock_s;
short state;
int* pageOwner;
int id_site[MAX_USER];
struct sockaddr_in addr_list[MAX_USER];
int nb_sites;
bool error = false;
void* addr_dsm;
unsigned long size_dsm;
void* dsm_requested[2]; // part of the dsm requested

pthread_mutex_t mutex;
pthread_cond_t condition;



/************************************Handler SIGSEGV********************************/
static void handler_sig(int sig, siginfo_t *si, void *unused){
	void* addr = si->si_addr;
	if ((addr < dsm_requested[0]) || (addr > dsm_requested[1])){
		// Throw a new SIGSEGV
		struct sigaction sa;
		sa.sa_flags = 0;
		sigemptyset(&sa.sa_mask);
		sa.sa_handler = SIG_DFL;
		if (sigaction(SIGSEGV, &sa, NULL) == -1){
			perror("sigaction");
			error = true;
			return;
		}
	}

	int id_page = ((addr - addr_dsm) / SIZE_PAGE);
	pthread_mutex_lock(&mutex);
	clock_s++;
	int val = send_req_page(id_site[pageOwner[id_page]], id_page, clock_s);
	if (val < 0) error = true;
	pthread_cond_wait(&condition, &mutex);
	pthread_mutex_unlock(&mutex);
}



/************************************Thread Message*********************************/

static inline unsigned long max(unsigned long a, unsigned long b){
	unsigned long m = (a > b) ? a : b;
	return m;
}

// A voir ou verrouiller le mutex
// A definir
int recv_req_connection(int fd);
int recv_rep_connection(int fd);

int recv_new_site(int fd){
	int id, val;
	val = full_read(fd, &id, sizeof(int));
	if (val < 0) return val;

	id_site[id] = fd;
	return 0;
}

int recv_hello(int fd);
int recv_req_mutex(int fd);
int recv_rep_mutex(int fd);

int recv_req_page(int fd){
	int id_page, val;
	val = full_read(fd, &id_page, sizeof(int));
	if (val < 0) return val;

	void* addr = addr_dsm + (id_page * SIZE_PAGE);
	char buf[SIZE_PAGE];
	memcpy(buf, addr, SIZE_PAGE);

	pthread_mutex_lock(&mutex);
	clock_s++;
	val = full_write(fd, buf, SIZE_PAGE);
	pthread_mutex_unlock(&mutex);
	if (val < 0) return val;

	return 0;
}

int recv_rep_page(int fd){
	int id_page, val;
	val = full_read(fd, &id_page, sizeof(int));
	if (val < 0) return val;

	void* addr = addr_dsm + (id_page * SIZE_PAGE);
	val = mprotect(addr, 20, PROT_READ | PROT_WRITE);
	if (val == -1){
		perror("mprotect");
		return val;
	}

	char buf[SIZE_PAGE];
	val = full_read(fd, buf, SIZE_PAGE);
	if (val < 0) return val;

	memcpy(addr, buf, SIZE_PAGE);

	pthread_mutex_lock(&mutex);
	pthread_cond_signal(&condition);
	pthread_mutex_unlock(&mutex);

	return 0;
}

int recv_invalidate(int fd){
	int id_page, val;
	val = full_read(fd, &id_page, sizeof(int));
	if (val < 0) return val;

	void* addr = addr_dsm + (id_page * SIZE_PAGE);
	val = mprotect(addr, 20, PROT_NONE);
	if (val == -1){
		perror("mprotect");
		return val;
	}

	return 0;
}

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
			goto tag_error;
		}

		i = -1;
		while(retval > 0){
			i++;
			if (poll_list[i].revents & POLLIN){
				int val;
				short message;
				unsigned long h;

				val = full_read(id_site[i], &message, sizeof(short));
				if (val < 0) goto tag_error;

				val = full_read(id_site[i], &h, sizeof(unsigned long));
				if (val < 0) goto tag_error;

				// Update clock
				clock_s = max(clock_s, h) + 1;
				retval--;

				switch(message){
					case REQ_CONNECTION:
						val = recv_req_connection(id_site[i]);
						if (val < 0) goto tag_error;
						break;
					case REP_CONNECTION:
						val = recv_rep_connection(id_site[i]);
						if (val < 0) goto tag_error;
						break;
					case NEW_SITE:
						val = recv_new_site(id_site[i]);
						if (val < 0) goto tag_error;
						break;
					case HELLO:
						val = recv_hello(id_site[i]);
						if (val < 0) goto tag_error;
						break;
					case REQ_MUTEX:
						val = recv_req_mutex(id_site[i]);
						if (val < 0) goto tag_error;
						break;
					case REP_MUTEX:
						val = recv_rep_mutex(id_site[i]);
						if (val < 0) goto tag_error;
						break;
					case REQ_PAGE:
						val = recv_req_page(id_site[i]);
						if (val < 0) goto tag_error;
						break;
					case REP_PAGE:
						val = recv_rep_page(id_site[i]);
						if (val < 0) goto tag_error;
						break;
					case INVALIDATE:
						val = recv_invalidate(id_site[i]);
						if (val < 0) goto tag_error;
						break;
					case END:
						val = recv_end(id_site[i]);
						if (val < 0) goto tag_error;
						break;
					default:
						goto tag_error;
				}
			}
		}
	}
	tag_error: // utilise pour detecter l'erreur en sortie de thread
		error = true;
		return NULL;
}



/**************************************DSM API**************************************/

int initialisation(){
	SIZE_PAGE = getpagesize();
	pageOwner = (int*) malloc(sizeof(int)*SIZE_PAGE);
	if (pageOwner == NULL) return -1;

	struct sigaction sa;
	sa.sa_flags = SA_SIGINFO;
	sigemptyset(&sa.sa_mask);
	sa.sa_sigaction = handler_sig;
	if (sigaction(SIGSEGV, &sa, NULL) == -1){
		perror("sigaction");
		return -2;
	}

	pthread_mutex_init(&mutex, NULL);
	pthread_cond_init(&condition, NULL);
	return 0;
}


void *init_dsm(size_t size){
	int val = initialisation();
	if (val == -1) return NULL;
	if (val == -2){
		free(pageOwner);
		return NULL;
	}

	// Suite
	return NULL; // pour enlever les warning
}


size_t *connect_dsm(struct sockaddr_in addr){
	int val = initialisation();
	if (val == -1) return NULL;
	if (val == -2){
		free(pageOwner);
		return NULL;
	}

	// Suite
	return NULL; // pour enlever les warning
}


