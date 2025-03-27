/* Library + handler & page management */
#include "dsm.h"
#include "network.h"
#include "message.h"
#include <netinet/in.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <poll.h>
#include <pthread.h>
#include <sys/mman.h>
#include <stdbool.h>
#include <signal.h>

/*********************************GLOBAL VARIABLES************************************/

static int SIZE_PAGE; // initialisation impossible statiquement

int my_fd;
uint64_t clock_s;
uint8_t state;
int* pageOwner;
int fd_site[MAX_USER];
struct sockaddr_in sockaddr_list[MAX_USER];
int nb_sites;
bool error = false;
void* addr_dsm;
uint64_t size_dsm;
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
	int val = send_req_page(fd_site[pageOwner[id_page]], id_page, clock_s);
	if (val < 0) error = true;
	pthread_cond_wait(&condition, &mutex);
	pthread_mutex_unlock(&mutex);
}



/************************************Thread Message*********************************/

static inline uint64_t max(uint64_t a, uint64_t b){
	uint64_t m = (a > b) ? a : b;
	return m;
}

static inline uint8_t sockaddr_in_equals(struct sockaddr_in* a, struct sockaddr_in* b){
	if (a->sin_family == b->sin_family && a->sin_port == b->sin_port && a->sin_addr.s_addr == b->sin_addr.s_addr){
		return 1;
	}
	return 0;
}

// A voir ou verrouiller le mutex
// A definir

// A voir case 1, je m'en occupe !
int recv_req_connection(int fd){
	int val, nb_pages;

	nb_pages = size_dsm / SIZE_PAGE;
	nb_pages += ((size_dsm % SIZE_PAGE) > 0 ? 1 : 0);

	pthread_mutex_lock(&mutex);
	val = send_rep_connection(fd, size_dsm, nb_sites, sockaddr_list, nb_pages, pageOwner, clock_s);
	fd_site[nb_sites] = fd;
	// le thread accept gere sockaddr_list
	nb_sites++;
	pthread_mutex_unlock(&mutex);

	if (val < 0) return val;
	return 0;
}


int recv_rep_connection(int fd){
	int val, filedesc, nb_pages;

	pthread_mutex_lock(&mutex);

	val = full_read(fd, &size_dsm, sizeof(uint64_t));
	if (val < 0) return val;

	nb_pages = size_dsm / SIZE_PAGE;
	nb_pages += ((size_dsm % SIZE_PAGE) > 0 ? 1 : 0);
	pageOwner = (int*) malloc(sizeof(int)*nb_pages);
	if (pageOwner == NULL) return -1;

	val = full_read(fd, &nb_sites, sizeof(int));
	if (val < 0) return val;

	uint16_t port;
	uint32_t ip;
	for (int i = 0; i < nb_sites; i++){

		val = full_read(fd, &port, sizeof(uint16_t));
		if (val < 0) return val;

		val = full_read(fd, &ip, sizeof(uint32_t));
		if (val < 0) return val;

		sockaddr_list[i+1].sin_family = AF_INET;
		sockaddr_list[i+1].sin_port = ntohs(port);
        sockaddr_list[i+1].sin_addr.s_addr = ntohl(ip);
		
	}

	// A voir le &pageOwner
	val = full_read(fd, pageOwner, sizeof(int)*nb_pages);
	if (val < 0) return val;

	nb_sites++;
	fd_site[0] = -1;
	// sockaddr_list[0] -> rempli par le init listen socket
	addr_dsm = mmap(0, size_dsm, PROT_NONE, MAP_ANONYMOUS, -1, 0);
	if (addr_dsm == MAP_FAILED){
		perror("mmap");
		return -1;
	}

	for (int i = 2; i < nb_sites; i++){
		filedesc = init_communication_socket(sockaddr_list[i].sin_addr.s_addr, sockaddr_list[i].sin_port);
		if (filedesc == -1){
			return -1;
		}
		fd_site[i] = filedesc;
	}

	pthread_mutex_unlock(&mutex);
	return 0;
}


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
		if (fd_site[i] != -1){
			poll_list[i].fd = fd_site[i];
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
				uint8_t message;
				uint64_t h;

				val = full_read(fd_site[i], &message, sizeof(uint8_t));
				if (val < 0) goto tag_error;

				val = full_read(fd_site[i], &h, sizeof(uint64_t));
				if (val < 0) goto tag_error;

				// Update clock
				clock_s = max(clock_s, h) + 1;
				retval--;

				switch(message){
					case REQ_CONNECTION:
						val = recv_req_connection(fd_site[i]);
						if (val < 0) goto tag_error;
						break;
					case REP_CONNECTION:
						val = recv_rep_connection(fd_site[i]);
						if (val < 0) goto tag_error;
						break;
					case REQ_MUTEX:
						val = recv_req_mutex(fd_site[i]);
						if (val < 0) goto tag_error;
						break;
					case REP_MUTEX:
						val = recv_rep_mutex(fd_site[i]);
						if (val < 0) goto tag_error;
						break;
					case REQ_PAGE:
						val = recv_req_page(fd_site[i]);
						if (val < 0) goto tag_error;
						break;
					case REP_PAGE:
						val = recv_rep_page(fd_site[i]);
						if (val < 0) goto tag_error;
						break;
					case INVALIDATE:
						val = recv_invalidate(fd_site[i]);
						if (val < 0) goto tag_error;
						break;
					case END:
						val = recv_end(fd_site[i]);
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


